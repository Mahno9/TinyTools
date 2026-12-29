#include "WebViewContainer.h"
#include "../app/Logging.h"
#include "../models/ResourceManager.h"
#include <QApplication>
#include <QChildEvent>
#include <QDebug>
#include <QDesktopServices>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMessageBox>
#include <QPointer>
#include <QStandardPaths>
#include <QTimer>
#include <QWebEngineDownloadRequest>
#include <QWebEngineNewWindowRequest>
#include <QWebEngineProfile>
#include <QWebEngineSettings>
#include <QWheelEvent>

namespace {
constexpr int MAX_CRASH_RELOADS = 3;
// Long enough for a chat answer to finish streaming in a hidden tab.
constexpr int FREEZE_DELAY_MS = 5 * 60 * 1000;

bool isWebUrl(const QUrl &url) {
  return url.scheme() == QLatin1String("http") ||
         url.scheme() == QLatin1String("https");
}

void onDownloadRequested(QWebEngineDownloadRequest *request) {
  // The dialog runs an event loop, so the request may be gone afterwards.
  QPointer<QWebEngineDownloadRequest> download(request);
  const QString path = QFileDialog::getSaveFileName(
      QApplication::activeWindow(), QObject::tr("Save File"),
      QDir(download->downloadDirectory()).filePath(download->downloadFileName()));
  if (!download)
    return;
  if (path.isEmpty()) {
    download->cancel();
    return;
  }

  const QFileInfo target(path);
  download->setDownloadDirectory(target.absolutePath());
  download->setDownloadFileName(target.fileName());
  QObject::connect(
      request, &QWebEngineDownloadRequest::isFinishedChanged, request,
      [request, path]() {
        if (request->state() ==
            QWebEngineDownloadRequest::DownloadInterrupted) {
          qWarning() << "Download failed:" << request->interruptReasonString();
          QMessageBox::warning(QApplication::activeWindow(),
                               QObject::tr("Download failed"),
                               QObject::tr("Could not save %1: %2")
                                   .arg(QDir::toNativeSeparators(path),
                                        request->interruptReasonString()));
        }
      });
  download->accept();
}

// Custom QWebEnginePage to capture console logs (debug builds/runs only -
// page console output can contain page data and must not land in user logs).
class LoggingWebEnginePage : public QWebEnginePage {
public:
  explicit LoggingWebEnginePage(QWebEngineProfile *profile,
                                QObject *parent = nullptr)
      : QWebEnginePage(profile, parent) {}

protected:
  void javaScriptConsoleMessage(JavaScriptConsoleMessageLevel level,
                                const QString &message, int lineNumber,
                                const QString &sourceID) override {
    if (!Logging::isDebugEnabled())
      return;
    qDebug().noquote() << QString("[JS][%1] %2 (%3:%4)")
                              .arg(int(level))
                              .arg(message, sourceID,
                                   QString::number(lineNumber));
  }
};

// Static persistent profile shared across all WebViewContainers
QWebEngineProfile *getPersistentProfile() {
  static QWebEngineProfile *profile = nullptr;
  if (!profile) {
    QString storagePath =
        QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    // Parent to qApp so Qt destroys the profile when QApplication exits.
    // MainWindow (and its WebViewContainers/pages) is deleted by
    // Application::~Application() before QApplication runs its children
    // cleanup, ensuring correct destruction order.
    profile = new QWebEngineProfile("TinyTools", qApp);
    profile->setPersistentStoragePath(storagePath + "/WebEngineData");
    profile->setCachePath(storagePath + "/WebEngineCache");
    profile->setPersistentCookiesPolicy(
        QWebEngineProfile::AllowPersistentCookies);
    QObject::connect(profile, &QWebEngineProfile::downloadRequested, profile,
                     &onDownloadRequested);
  }
  return profile;
}
} // namespace

WebViewContainer::WebViewContainer(QWidget *parent) : QWebEngineView(parent) {
  // Configure page with persistent profile for cookie/auth persistence
  QWebEnginePage *page = new LoggingWebEnginePage(getPersistentProfile(), this);
  setPage(page);

  QWebEngineSettings *settings = page->settings();
  settings->setAttribute(QWebEngineSettings::JavascriptEnabled, true);
  settings->setAttribute(QWebEngineSettings::JavascriptCanOpenWindows, false);
  settings->setAttribute(QWebEngineSettings::LocalContentCanAccessRemoteUrls,
                         true);
  settings->setAttribute(QWebEngineSettings::LocalStorageEnabled, true);
  settings->setAttribute(QWebEngineSettings::AutoLoadIconsForPage, true);
  settings->setAttribute(QWebEngineSettings::HyperlinkAuditingEnabled, false);
  settings->setAttribute(QWebEngineSettings::ShowScrollBars, false);
  // Disabled: web pages must not read the OS clipboard directly.
  // Text is injected via window.tinyToolsClipboard global instead.
  settings->setAttribute(QWebEngineSettings::JavascriptCanAccessClipboard,
                         false);

  connect(page, &QWebEnginePage::loadFinished, this,
          &WebViewContainer::onLoadFinished);
  connect(page, &QWebEnginePage::loadProgress, this,
          [this](int progress) { m_progress = progress; });
  connect(page, &QWebEnginePage::iconChanged, this, [this](const QIcon &icon) {
    // Null while navigating; a login page of another site has its own icon.
    if (!icon.isNull() && url().host() == m_resourceUrl.host())
      emit siteIconChanged(m_resourceId, icon);
  });
  connect(page, &QWebEnginePage::renderProcessTerminated, this,
          &WebViewContainer::onRenderProcessTerminated);
  connect(page, &QWebEnginePage::newWindowRequested, this,
          &WebViewContainer::onNewWindowRequested);

  m_freezeTimer = new QTimer(this);
  m_freezeTimer->setSingleShot(true);
  m_freezeTimer->setInterval(FREEZE_DELAY_MS);
  connect(m_freezeTimer, &QTimer::timeout, this,
          &WebViewContainer::freezeIfIdle);

  // Install event filter on focus proxy to catch wheel events
  if (focusProxy()) {
    focusProxy()->installEventFilter(this);
  }
}

void WebViewContainer::loadResource(const WebResource &resource) {
  wake();
  m_pendingOpen.reset();
  m_resourceId = resource.id;
  setZoomFactor(resource.zoomFactor);

  if (!resource.isValid()) {
    qWarning() << "Refusing to load invalid resource:" << resource.url;
    m_resourceUrl.clear();
    showErrorPage(tr("Invalid URL: %1").arg(resource.url));
    return;
  }

  m_resourceUrl = QUrl(resource.url);
  m_hasLoadedOk = false;
  m_crashCount = 0;

  qInfo() << "Loading resource:" << resource.name << m_resourceUrl.toString();
  load(m_resourceUrl);
}

void WebViewContainer::insertText(const QString &text) {
  runOpenScript(false, text);
}

void WebViewContainer::insertAltText(const QString &text) {
  runOpenScript(true, text);
}

void WebViewContainer::runOpenScript(bool alt, const QString &text) {
  // m_hasLoadedOk covers the moment right after load(), when the page does not
  // report isLoading() yet.
  if (isLoading() || !m_hasLoadedOk) {
    m_pendingOpen = qMakePair(alt, text);
    return;
  }

  // Always fetch the current script from ResourceManager so edits in the
  // settings dialog take effect without recreating the view.
  WebResource resource =
      ResourceManager::instance()->getResourceById(m_resourceId);
  if (!resource.isValid()) {
    return;
  }
  const QString script = alt ? resource.altOpenScript : resource.openScript;
  if (script.isEmpty()) {
    return;
  }

  // Safely escape the text by wrapping in a JSON array
  QJsonArray jsonArray;
  jsonArray.append(text);
  QString safeJson = QJsonDocument(jsonArray).toJson(QJsonDocument::Compact);
  QString code = QString("window.tinyToolsClipboard = %1[0];").arg(safeJson);

  // Inject the clipboard global, run the user script, then schedule cleanup
  // so page scripts cannot read the injected text indefinitely. The delay
  // gives async user scripts (waiting for elements etc.) a grace period.
  page()->runJavaScript(code, [this, script](const QVariant &) {
    page()->runJavaScript(script, [this](const QVariant &) {
      page()->runJavaScript(
          "setTimeout(function(){"
          " try { delete window.tinyToolsClipboard; } catch(e) {}"
          "}, 5000);");
    });
  });
}

void WebViewContainer::reloadPage() {
  wake();
  if (m_resourceUrl.isValid() && !isWebUrl(url())) {
    // Currently showing an internal error page: navigate back to the resource.
    load(m_resourceUrl);
  } else {
    reload();
  }
}

bool WebViewContainer::isLoading() const {
  return page() && page()->isLoading();
}

void WebViewContainer::onLoadFinished(bool ok) {
  if (ok) {
    emit pageLoaded(true);
    if (!isWebUrl(url())) {
      return; // Internal error page: no scripts needed.
    }
    m_hasLoadedOk = true;
    m_crashCount = 0;

    WebResource resource =
        ResourceManager::instance()->getResourceById(m_resourceId);
    if (resource.isValid() && !resource.initScript.isEmpty()) {
      page()->runJavaScript(resource.initScript);
    }
    if (m_pendingOpen) {
      const auto [alt, text] = *std::exchange(m_pendingOpen, std::nullopt);
      runOpenScript(alt, text);
    }
  } else {
    qWarning() << "Page load failed:" << m_resourceUrl.toString();
    m_pendingOpen.reset();
    emit pageLoaded(false);
    // loadFinished(false) also fires for aborted navigations on an already
    // rendered page; only replace content that never loaded successfully.
    if (!m_hasLoadedOk) {
      showErrorPage(tr("Failed to load %1").arg(m_resourceUrl.toString()));
    }
  }
}

void WebViewContainer::onRenderProcessTerminated(
    QWebEnginePage::RenderProcessTerminationStatus status, int exitCode) {
  if (status == QWebEnginePage::NormalTerminationStatus) {
    return;
  }

  qCritical() << "Render process terminated, status:" << status
              << "exit code:" << exitCode;

  m_hasLoadedOk = false;
  ++m_crashCount;
  if (m_crashCount <= MAX_CRASH_RELOADS) {
    // Exponential-ish backoff: 1s, 2s, 3s.
    QTimer::singleShot(1000 * m_crashCount, this, &QWebEngineView::reload);
  } else {
    showErrorPage(tr("The page crashed repeatedly."));
  }
}

void WebViewContainer::showErrorPage(const QString &message) {
  const QString retryHref =
      m_resourceUrl.isValid() ? m_resourceUrl.toString().toHtmlEscaped()
                              : QString();
  const QString retryLink =
      retryHref.isEmpty()
          ? QString()
          : QString("<p><a href=\"%1\">Retry</a></p>")
                .arg(retryHref);

  const QString html =
      QString("<html style='color-scheme:light dark'>"
              "<body style='margin:0;font-family:sans-serif;"
              "display:flex;align-items:center;"
              "justify-content:center;height:100vh'>"
              "<div style='text-align:center'><h2>%1</h2>%2</div>"
              "</body></html>")
          .arg(message.toHtmlEscaped(), retryLink);
  setHtml(html);
}

void WebViewContainer::onNewWindowRequested(
    QWebEngineNewWindowRequest &request) {
  const QUrl target = request.requestedUrl();
  const bool isTab =
      request.destination() == QWebEngineNewWindowRequest::InNewTab ||
      request.destination() == QWebEngineNewWindowRequest::InNewBackgroundTab;
  if (isTab && isWebUrl(target) && target.host() != url().host()) {
    QDesktopServices::openUrl(target);
    return;
  }

  // Login pop-ups and same-site links need this app's cookies and
  // window.opener. Being a child keeps the pop-up above an always-on-top main
  // window and deletes its page before the profile.
  auto *popup = new QWebEngineView(window());
  popup->setWindowFlag(Qt::Window);
  popup->setAttribute(Qt::WA_DeleteOnClose);
  auto *popupPage = new LoggingWebEnginePage(page()->profile(), popup);
  popup->setPage(popupPage);
  connect(popupPage, &QWebEnginePage::newWindowRequested, this,
          &WebViewContainer::onNewWindowRequested);
  connect(popupPage, &QWebEnginePage::windowCloseRequested, popup,
          &QWidget::close);
  // There is no address bar: show the host so a login can be checked.
  connect(popupPage, &QWebEnginePage::urlChanged, popup,
          [popup](const QUrl &url) { popup->setWindowTitle(url.host()); });

  const QSize size = request.requestedGeometry().size();
  popup->resize(size.width() > 100 && size.height() > 100 ? size
                                                          : QSize(600, 700));
  request.openIn(popupPage);
  popup->show();
}

void WebViewContainer::freezeIfIdle() {
  // The recommended state stays Active while the page plays audio, loads etc.
  if (page()->recommendedState() == QWebEnginePage::LifecycleState::Active) {
    m_freezeTimer->start();
    return;
  }
  // ponytail: freezing stops background CPU use but frees no memory. Discarding
  // three real tabs freed about 90 of 710 MB, at the price of a reload and lost
  // unsaved input. Use it if memory matters more.
  page()->setLifecycleState(QWebEnginePage::LifecycleState::Frozen);
}

void WebViewContainer::wake() {
  page()->setLifecycleState(QWebEnginePage::LifecycleState::Active);
  if (!isVisible()) {
    m_freezeTimer->start();
  }
}

void WebViewContainer::showEvent(QShowEvent *event) {
  m_freezeTimer->stop();
  QWebEngineView::showEvent(event); // Also makes a frozen page active again
}

void WebViewContainer::hideEvent(QHideEvent *event) {
  QWebEngineView::hideEvent(event);
  m_freezeTimer->start();
}

bool WebViewContainer::eventFilter(QObject *obj, QEvent *event) {
  if (event->type() == QEvent::Wheel) {
    QWheelEvent *wheelEvent = static_cast<QWheelEvent *>(event);
    if (wheelEvent->modifiers() & Qt::ControlModifier) {
      const double step = 0.1; // 10% per scroll step
      double currentZoom = zoomFactor();

      if (wheelEvent->angleDelta().y() > 0) {
        currentZoom = qMin(currentZoom + step, 3.0);
      } else {
        currentZoom = qMax(currentZoom - step, 0.3);
      }

      setZoomFactor(currentZoom);
      emit zoomChanged(m_resourceId, currentZoom);
      return true; // Event handled
    }
  }
  return QWebEngineView::eventFilter(obj, event);
}

void WebViewContainer::childEvent(QChildEvent *event) {
  QWebEngineView::childEvent(event);
  // When child is added (render widget), install event filter
  if (event->added() && focusProxy()) {
    focusProxy()->installEventFilter(this);
  }
}
