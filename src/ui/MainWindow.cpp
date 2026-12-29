#include "MainWindow.h"
#include "../core/ClipboardManager.h"
#include "../models/AppConfig.h"
#include "../models/ResourceManager.h"
#include "../models/WebResource.h"
#include "SettingsDialog.h"
#include "Theme.h"
#include "WebViewContainer.h"
#include <QAction>
#include <QAbstractButton>
#include <QApplication>
#include <QCloseEvent>
#include <QCursor>
#include <QDebug>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QProgressBar>
#include <QPushButton>
#include <QScreen>
#include <QStackedWidget>
#include <QStyleHints>
#include <QTabBar>
#include <QTimer>
#include <QVBoxLayout>
#include <QWindow>

#ifdef Q_OS_WIN
#include <windows.h>
#include <windowsx.h>
#elif defined(__linux__)
#include <X11/Xatom.h>
#include <X11/Xlib.h>
static constexpr int kX11PropertyNotify = PropertyNotify;
#undef Bool
#undef Status
#undef None
#undef KeyPress
#undef KeyRelease
#undef FocusIn
#undef FocusOut
#undef FontChange
#undef CursorShape
#undef Expose
#undef PropertyNotify

namespace {
Display *sharedX11Display() {
  if (!QGuiApplication::platformName().contains(QLatin1String("xcb"))) {
    return nullptr;
  }
  static Display *s_display = XOpenDisplay(nullptr);
  return s_display;
}
} // namespace
#endif

namespace {
constexpr int HEADER_HEIGHT = 40;
constexpr int DRAG_SPACE = 28; // Free header space kept for moving the window
constexpr int PAGE_RADIUS = 8;
#ifdef Q_OS_WIN
constexpr int WINDOW_RADIUS = 11;
#else
constexpr int WINDOW_RADIUS = 0; // The window is not translucent here
#endif

// Web pages cannot be clipped to rounded corners, so this paints the window
// color over the corners of the page.
class PageCorners : public QWidget {
public:
  explicit PageCorners(QWidget *parent) : QWidget(parent) {
    setAttribute(Qt::WA_TransparentForMouseEvents);
  }

protected:
  void resizeEvent(QResizeEvent *) override {
    const int r = PAGE_RADIUS;
    QRegion corners(0, 0, r, r);
    corners += QRect(width() - r, 0, r, r);
    corners += QRect(0, height() - r, r, r);
    corners += QRect(width() - r, height() - r, r, r);
    setMask(corners);
  }

  void paintEvent(QPaintEvent *) override {
    QPainterPath outside;
    outside.addRect(rect());
    QPainterPath page;
    page.addRoundedRect(rect(), PAGE_RADIUS, PAGE_RADIUS);
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.fillPath(outside.subtracted(page), Theme::colors().frame);
  }
};

QPushButton *createHeaderButton(const QString &iconName, const QString &toolTip,
                                QWidget *parent) {
  auto *button = new QPushButton(parent);
  button->setProperty("kind", "tool");
  button->setIcon(Theme::icon(iconName));
  button->setIconSize({17, 17});
  button->setFixedSize(28, 28);
  button->setFocusPolicy(Qt::TabFocus); // A click keeps the focus in the page
  button->setToolTip(toolTip);
  button->setAccessibleName(toolTip);
  return button;
}
} // namespace

MainWindow::MainWindow(ClipboardManager *clipboardManager, QWidget *parent)
    : QMainWindow(parent), m_clipboardManager(clipboardManager) {
  AppConfig *config = AppConfig::instance();

  setupUI();
  setupWindowFlags(config->getAlwaysOnTop());
  setupWebView();

  // Frameless windows have no title bar to drag or native borders to resize,
  // so the window itself must handle both (see eventFilter).
  qApp->installEventFilter(this);
  setMinimumSize(400, 300);

  resize(config->getWindowWidth(), config->getWindowHeight());
  move(config->getWindowX(), config->getWindowY());
  fitToScreen();
  setWindowOpacity(config->getWindowOpacity() / 100.0); // showEvent does the rest

  // Open pages keep their old color scheme until they are reloaded.
  // Queued: the signal comes before the palette and WebEngine are updated.
  connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged, this,
          [this]() {
            update();
            for (WebViewContainer *view : std::as_const(m_resourceViews)) {
              view->reloadPage();
            }
          },
          Qt::QueuedConnection);

  // Connect to ResourceManager signals
  ResourceManager *rm = ResourceManager::instance();
  connect(rm, &ResourceManager::resourcesChanged, this,
          &MainWindow::refreshResources);
  connect(rm, &ResourceManager::activeResourceChanged, this,
          &MainWindow::switchToResourceById);
  connect(rm, &ResourceManager::resourceRemoved, this,
          &MainWindow::onResourceRemoved);
  connect(rm, &ResourceManager::resourceUpdated, this,
          &MainWindow::onResourceUpdated);

  refreshResources(); // Also opens the startup resource
}

MainWindow::~MainWindow() {
  updateEdgeCursor(Qt::Edges());
  saveState();
}

void MainWindow::saveState() {
  if (!isMinimized() && !isMaximized()) {
    AppConfig *config = AppConfig::instance();
    config->setWindowWidth(width());
    config->setWindowHeight(height());
    config->setWindowX(x());
    config->setWindowY(y());
  }
  // Writes the whole config, including the last used tab and zoom levels.
  ResourceManager::instance()->saveToConfig();
}

void MainWindow::fitToScreen() {
  const QScreen *screen = QGuiApplication::screenAt(geometry().center());
  if (!screen)
    screen = QGuiApplication::primaryScreen();
  if (!screen)
    return;

  const QRect area = screen->availableGeometry();
  resize(size().boundedTo(area.size()));
  move(qBound(area.left(), x(), area.right() + 1 - width()),
       qBound(area.top(), y(), area.bottom() + 1 - height()));
}

void MainWindow::setupUI() {
  QWidget *centralWidget = new QWidget(this);
  QVBoxLayout *layout = new QVBoxLayout(centralWidget);
  // The free edge around the page is where the window is resized.
  layout->setContentsMargins(RESIZE_MARGIN, 0, RESIZE_MARGIN, RESIZE_MARGIN);
  layout->setSpacing(0);
  setCentralWidget(centralWidget);

  // Custom title bar, also used to drag the window
  m_dragHandle = new QWidget(this);
  m_dragHandle->setFixedHeight(HEADER_HEIGHT);
  // Needed for edge-resize cursor feedback without a button held down.
  m_dragHandle->setMouseTracking(true);

  QHBoxLayout *header = new QHBoxLayout(m_dragHandle);
  header->setContentsMargins(0, 2, 0, 0);
  header->setSpacing(2);

  m_tabBar = new QTabBar(m_dragHandle);
  m_tabBar->setDrawBase(false);
  m_tabBar->setExpanding(false);
  m_tabBar->setIconSize({18, 18});
  m_tabBar->setElideMode(Qt::ElideRight);
  m_tabBar->setFocusPolicy(Qt::TabFocus);
  m_tabBar->setMouseTracking(true);
  m_tabBar->setContextMenuPolicy(Qt::CustomContextMenu);
  connect(m_tabBar, &QTabBar::currentChanged, this, &MainWindow::onTabChanged);
  connect(m_tabBar, &QTabBar::customContextMenuRequested, this,
          &MainWindow::onTabContextMenuRequested);
  header->addWidget(m_tabBar);
  header->addStretch();

  m_pinButton =
      createHeaderButton("pin", tr("Keep on top of other windows"), m_dragHandle);
  m_pinButton->setCheckable(true);
  connect(m_pinButton, &QPushButton::clicked, this,
          &MainWindow::toggleAlwaysOnTop);
  header->addWidget(m_pinButton);

  m_settingsButton = createHeaderButton("settings", tr("Settings"), m_dragHandle);
  connect(m_settingsButton, &QPushButton::clicked, this,
          &MainWindow::onSettingsRequested);
  header->addWidget(m_settingsButton);

  m_minimizeButton = createHeaderButton("minimize", tr("Minimize"), m_dragHandle);
  connect(m_minimizeButton, &QPushButton::clicked, this,
          &MainWindow::showMinimized);
  header->addWidget(m_minimizeButton);

  m_closeButton = createHeaderButton("close", tr("Close"), m_dragHandle);
  m_closeButton->setObjectName("windowClose");
  // close() (not hide()) so closeEvent can honor the "Close to tray" setting.
  connect(m_closeButton, &QPushButton::clicked, this, &MainWindow::close);
  header->addWidget(m_closeButton);

  layout->addWidget(m_dragHandle);

  // Always takes its space, so the page does not jump when loading ends.
  m_loadProgress = new QProgressBar(this);
  m_loadProgress->setFixedHeight(2);
  m_loadProgress->setTextVisible(false);
  m_loadProgress->setRange(0, 100);
  layout->addWidget(m_loadProgress);
  layout->addSpacing(2);

  // Refresh shortcuts (F5 / Ctrl+R)
  m_refreshAction = new QAction(tr("Refresh"), this);
  m_refreshAction->setShortcuts({QKeySequence("F5"), QKeySequence("Ctrl+R")});
  connect(m_refreshAction, &QAction::triggered, this,
          &MainWindow::reloadCurrentResource);
  addAction(m_refreshAction);
}

void MainWindow::setupWindowFlags(bool alwaysOnTop) {
  m_pinButton->setChecked(alwaysOnTop);
  Qt::WindowFlags flags = Qt::Window | Qt::FramelessWindowHint;
  if (alwaysOnTop) {
    flags |= Qt::WindowStaysOnTopHint;
  }
  setWindowFlags(flags);
#ifdef Q_OS_WIN
  setAttribute(Qt::WA_TranslucentBackground);
  setAttribute(Qt::WA_NoSystemBackground);
#endif
}

void MainWindow::setupWebView() {
  m_stackedWidget = new QStackedWidget(this);
  static_cast<QVBoxLayout *>(centralWidget()->layout())
      ->addWidget(m_stackedWidget, 1);

  // Shown while there are no sites
  auto *emptyPage = new QWidget(m_stackedWidget);
  auto *emptyLayout = new QVBoxLayout(emptyPage);
  emptyLayout->setAlignment(Qt::AlignCenter);
  emptyLayout->setSpacing(12);
  auto *emptyText = new QLabel(tr("There are no sites to show."), emptyPage);
  auto *emptyButton = new QPushButton(tr("Open settings"), emptyPage);
  emptyButton->setProperty("kind", "primary");
  connect(emptyButton, &QPushButton::clicked, this,
          &MainWindow::onSettingsRequested);
  emptyLayout->addWidget(emptyText, 0, Qt::AlignCenter);
  emptyLayout->addWidget(emptyButton, 0, Qt::AlignCenter);
  m_stackedWidget->addWidget(emptyPage);

  m_pageCorners = new PageCorners(m_stackedWidget);
  m_stackedWidget->installEventFilter(this);

  // m_webView tracks the currently active view
  m_webView = nullptr;

  // Debounce timer: zoom and tab changes are saved after 500ms of idle
  m_saveTimer = new QTimer(this);
  m_saveTimer->setSingleShot(true);
  m_saveTimer->setInterval(500);
  connect(m_saveTimer, &QTimer::timeout, this,
          []() { ResourceManager::instance()->saveToConfig(); });
}

void MainWindow::refreshResources() {
  if (!m_tabBar)
    return; // Guard: setupUI() may not have run yet

  // Save current selection if possible
  QString previousId = m_currentResourceId;

  // Block signals to prevent tab change events during rebuild
  m_tabBar->blockSignals(true);

  while (m_tabBar->count() > 0) {
    m_tabBar->removeTab(0);
  }
  m_tabResourceIds.clear();

  const QList<WebResource> resources =
      ResourceManager::instance()->getAllResources();
  for (const WebResource &resource : resources) {
    if (resource.isEnabled) {
      const int tab =
          m_tabBar->addTab(Theme::siteIcon(resource), resource.name);
      m_tabBar->setTabData(tab, resource.name);
      m_tabBar->setTabToolTip(tab, resource.name);
      m_tabResourceIds.append(resource.id);
    }
  }

  m_tabBar->blockSignals(false);

  // Restore the selection; on startup that is the configured resource
  const QString targetId =
      previousId.isEmpty()
          ? ResourceManager::instance()->getStartupResource().id
          : previousId;
  if (m_tabResourceIds.contains(targetId)) {
    switchToResourceById(targetId);
  } else if (m_tabBar->count() > 0) {
    switchToResource(0);
  } else {
    qWarning() << "No enabled resources available";
    m_currentResourceId.clear();
    m_webView = nullptr;
    m_loadProgress->setValue(0);
    m_stackedWidget->setCurrentIndex(0); // The "no sites" page
  }
  fitTabs();
}

void MainWindow::fitTabs() {
  // Every tab shows its name if they all fit, otherwise only the current one.
  const auto setNames = [this](bool all) {
    for (int i = 0; i < m_tabBar->count(); ++i) {
      const bool named = all || i == m_tabBar->currentIndex();
      m_tabBar->setTabText(i, named ? m_tabBar->tabData(i).toString()
                                    : QString());
    }
  };
  const int buttons = 4 * (m_pinButton->width() + 2);
  const int available = width() - 2 * RESIZE_MARGIN - buttons - DRAG_SPACE;
  setNames(true);
  if (m_tabBar->sizeHint().width() > available)
    setNames(false);
}

void MainWindow::updateProgress() {
  m_loadProgress->setValue(
      m_webView && m_webView->isLoading() ? qMax(5, m_webView->progress()) : 0);
}

void MainWindow::onIconChanged(const QString &resourceId, const QIcon &icon) {
  if (Theme::saveSiteIcon(resourceId, icon)) {
    const int index = m_tabResourceIds.indexOf(resourceId);
    if (index >= 0)
      m_tabBar->setTabIcon(index, icon);
  }
}

void MainWindow::onTabChanged(int index) {
  fitTabs();
  if (index >= 0 && index < m_tabResourceIds.size()) {
    QString resourceId = m_tabResourceIds[index];
    if (resourceId != m_currentResourceId) {
      m_currentResourceId = resourceId;
      ResourceManager::instance()->setLastUsedResourceId(resourceId);
      m_saveTimer->start();
      loadCurrentResource();
    }
  }
}

void MainWindow::switchToResource(int index) {
  if (index >= 0 && index < m_tabBar->count()) {
    if (m_tabBar->currentIndex() == index) {
      // Already on this index (e.g. startup auto-select while signals
      // blocked): trigger the change logic manually.
      onTabChanged(index);
    } else {
      m_tabBar->setCurrentIndex(index);
    }
  }
}

void MainWindow::switchToResourceById(const QString &id) {
  int index = m_tabResourceIds.indexOf(id);
  if (index != -1) {
    switchToResource(index);
  }
}

void MainWindow::loadCurrentResource() {
  if (m_currentResourceId.isEmpty()) {
    return;
  }

  if (m_resourceViews.contains(m_currentResourceId)) {
    WebViewContainer *view = m_resourceViews[m_currentResourceId];
    m_stackedWidget->setCurrentWidget(view);
    m_webView = view;
    m_pageCorners->raise();
    updateProgress();

    // Ensure event filter is installed on focusProxy (may not exist at
    // creation time)
    if (view->focusProxy()) {
      view->focusProxy()->installEventFilter(this);
    }
    return;
  }

  // Create new view
  WebResource resource =
      ResourceManager::instance()->getResourceById(m_currentResourceId);
  if (!resource.isValid()) {
    qWarning() << "Resource invalid, cannot create view:" << m_currentResourceId;
    return;
  }

  WebViewContainer *view = new WebViewContainer(this);

  // Install event filter on both the view and its focus proxy.
  // The focus proxy is the actual widget that receives keyboard events.
  view->installEventFilter(this);
  if (view->focusProxy()) {
    view->focusProxy()->installEventFilter(this);
  }

  connect(view, &WebViewContainer::zoomChanged, this,
          &MainWindow::onZoomChanged);
  connect(view, &WebViewContainer::siteIconChanged, this,
          &MainWindow::onIconChanged);
  connect(view, &QWebEngineView::loadStarted, this, &MainWindow::updateProgress);
  connect(view, &QWebEngineView::loadProgress, this,
          &MainWindow::updateProgress);
  connect(view, &QWebEngineView::loadFinished, this,
          &MainWindow::updateProgress);

  view->loadResource(resource);

  m_stackedWidget->addWidget(view);
  m_stackedWidget->setCurrentWidget(view);
  m_resourceViews.insert(m_currentResourceId, view);
  m_webView = view;
  m_pageCorners->raise();
  updateProgress();
}

void MainWindow::onResourceRemoved(const QString &resourceId) {
  Theme::removeSiteIcon(resourceId);
  WebViewContainer *view = m_resourceViews.take(resourceId);
  if (!view)
    return;

  m_stackedWidget->removeWidget(view);
  if (m_webView == view) {
    m_webView = nullptr;
  }
  if (m_currentResourceId == resourceId) {
    m_currentResourceId.clear();
  }
  // Frees the underlying Chromium renderer instead of leaking it until exit.
  view->deleteLater();
}

void MainWindow::onResourceUpdated(const QString &resourceId) {
  WebViewContainer *view = m_resourceViews.value(resourceId);
  if (!view)
    return;

  WebResource resource =
      ResourceManager::instance()->getResourceById(resourceId);
  if (resource.isValid() && view->resourceUrl() != QUrl(resource.url)) {
    view->loadResource(resource); // URL changed: reload the tab now
  }
}

void MainWindow::reloadCurrentResource() {
  if (m_currentResourceId.isEmpty())
    return;
  if (m_resourceViews.contains(m_currentResourceId)) {
    m_resourceViews[m_currentResourceId]->reloadPage();
  } else {
    loadCurrentResource();
  }
}

void MainWindow::onTabContextMenuRequested(const QPoint &pos) {
  int index = m_tabBar->tabAt(pos);
  if (index == -1)
    return;

  QMenu menu(this);
  QAction *refreshAction = menu.addAction("Refresh");
  connect(refreshAction, &QAction::triggered, this, [this, index]() {
    if (index >= 0 && index < m_tabResourceIds.size()) {
      const QString id = m_tabResourceIds[index];
      if (m_resourceViews.contains(id)) {
        m_resourceViews[id]->reloadPage();
      } else if (id == m_currentResourceId) {
        loadCurrentResource();
      }
    }
  });
  menu.exec(m_tabBar->mapToGlobal(pos));
}

void MainWindow::showAndActivate() {
  if (isMinimized()) {
    showNormal();
  }
  show();

#ifdef Q_OS_WIN
  HWND hwnd = (HWND)winId();
  if (hwnd) {
    DWORD currentThreadId = GetCurrentThreadId();
    HWND foreground = GetForegroundWindow();
    if (foreground) {
      // Guard: GetForegroundWindow() can return NULL on secure desktop
      DWORD foregroundThreadId = GetWindowThreadProcessId(foreground, NULL);
      if (foregroundThreadId && currentThreadId != foregroundThreadId) {
        AttachThreadInput(foregroundThreadId, currentThreadId, TRUE);
        SetForegroundWindow(hwnd);
        SetFocus(hwnd);
        AttachThreadInput(foregroundThreadId, currentThreadId, FALSE);
      } else {
        SetForegroundWindow(hwnd);
      }
    } else {
      SetForegroundWindow(hwnd);
    }
  }
#elif defined(__linux__)
  if (Display *dpy = sharedX11Display()) {
    const Window w = static_cast<Window>(winId());
    if (w) {
      // Obtain a current X11 server timestamp via a dummy property change so
      // Mutter/GNOME Shell activates the window immediately instead of showing
      // a "TinyTools is ready" focus-stealing notification.
      const Atom tsAtom = XInternAtom(dpy, "_TINYTOOLS_TIMESTAMP_PING", False);
      const Atom userTimeAtom = XInternAtom(dpy, "_NET_WM_USER_TIME", False);
      const Atom activeWinAtom = XInternAtom(dpy, "_NET_ACTIVE_WINDOW", False);

      XSelectInput(dpy, w, PropertyChangeMask);
      unsigned char dummy = 0;
      XChangeProperty(dpy, w, tsAtom, XA_CARDINAL, 8, PropModeReplace, &dummy, 1);
      XFlush(dpy);

      Time serverTime = CurrentTime;
      XEvent propEv;
      if (XCheckTypedWindowEvent(dpy, w, kX11PropertyNotify, &propEv)) {
        serverTime = propEv.xproperty.time;
      } else {
        XSync(dpy, False);
        if (XCheckTypedWindowEvent(dpy, w, kX11PropertyNotify, &propEv)) {
          serverTime = propEv.xproperty.time;
        }
      }
      XSelectInput(dpy, w, NoEventMask);

      if (serverTime != CurrentTime) {
        const unsigned long ts = static_cast<unsigned long>(serverTime);
        XChangeProperty(dpy, w, userTimeAtom, XA_CARDINAL, 32, PropModeReplace,
                        reinterpret_cast<const unsigned char *>(&ts), 1);
      }

      XEvent xev = {};
      xev.xclient.type = ClientMessage;
      xev.xclient.serial = 0;
      xev.xclient.send_event = True;
      xev.xclient.display = dpy;
      xev.xclient.window = w;
      xev.xclient.message_type = activeWinAtom;
      xev.xclient.format = 32;
      xev.xclient.data.l[0] = 2; // 2 = pager / direct user action
      xev.xclient.data.l[1] = static_cast<long>(serverTime);
      xev.xclient.data.l[2] = 0;

      XSendEvent(dpy, DefaultRootWindow(dpy), False,
                 SubstructureRedirectMask | SubstructureNotifyMask, &xev);
      XMapRaised(dpy, w);
      XFlush(dpy);
    }
  }
#endif

  raise();
  activateWindow();

  // Its monitor may be gone: the title bar must be reachable
  const QRect titleBar(pos(), QSize(width(), m_dragHandle->height()));
  bool reachable = false;
  for (const QScreen *screen : QGuiApplication::screens()) {
    reachable = reachable || screen->availableGeometry().intersects(titleBar);
  }
  if (!reachable)
    fitToScreen();

  if (m_webView) {
    m_webView->setFocus();
  }
}

void MainWindow::insertClipboardText(bool useAltScript) {
  if (!m_clipboardManager || !m_webView)
    return;

  QString text = m_clipboardManager->getText();
  if (!text.isEmpty()) {
    if (useAltScript) {
      m_webView->insertAltText(text);
    } else {
      m_webView->insertText(text);
    }
  }
}

void MainWindow::toggleAlwaysOnTop() {
  const bool wasVisible = isVisible();
  Qt::WindowFlags flags = windowFlags();
  if (flags & Qt::WindowStaysOnTopHint) {
    flags &= ~Qt::WindowStaysOnTopHint;
  } else {
    flags |= Qt::WindowStaysOnTopHint;
  }
  // setWindowFlags() hides the window and recreates the native handle; only
  // re-show if it was visible so toggling from the tray does not pop up a
  // hidden window, and re-apply opacity to the new native handle.
  setWindowFlags(flags);
  if (wasVisible) {
    show();
  }
  m_pinButton->setChecked(flags & Qt::WindowStaysOnTopHint);
  AppConfig::instance()->setAlwaysOnTop(flags & Qt::WindowStaysOnTopHint);
  m_saveTimer->start();
  setOpacity(AppConfig::instance()->getWindowOpacity());
}

void MainWindow::onSettingsRequested() {
  // Create dialog WITHOUT parent to avoid modality issues with frameless
  // window. The parent relationship was causing nativeEvent to stop working
  // on Windows.
  SettingsDialog dialog(nullptr);
  dialog.setWindowModality(Qt::ApplicationModal);
  dialog.setAttribute(Qt::WA_DeleteOnClose, false);
  // Ensure dialog appears above the main window (which may have
  // WindowStaysOnTopHint)
  dialog.setWindowFlags(dialog.windowFlags() | Qt::WindowStaysOnTopHint);

  // Live opacity preview while the user drags the spinbox
  connect(&dialog, &SettingsDialog::testOpacity, this, &MainWindow::setOpacity);

  dialog.exec();
  // Also after Cancel: keeps what Apply saved and reverts the live preview.
  applySettings();

  activateWindow();
  raise();
}

void MainWindow::applySettings() {
  AppConfig *config = AppConfig::instance();

  bool alwaysOnTop = config->getAlwaysOnTop();
  bool currentlyOnTop = (windowFlags() & Qt::WindowStaysOnTopHint);
  if (alwaysOnTop != currentlyOnTop) {
    toggleAlwaysOnTop();
  }

  setOpacity(config->getWindowOpacity());
}

void MainWindow::setOpacity(int value) {
  const qreal opacity = qBound(0.2, value / 100.0, 1.0);
  setWindowOpacity(opacity);
  if (QWindow *win = windowHandle()) {
    win->setOpacity(opacity);
  }

#ifdef Q_OS_WIN
  // Direct Windows API: SetLayeredWindowAttributes bypasses Qt caching and
  // updates the alpha immediately (needed for live preview).
  HWND hwnd = (HWND)winId();
  if (hwnd) {
    LONG_PTR exStyle = GetWindowLongPtr(hwnd, GWL_EXSTYLE);
    if (!(exStyle & WS_EX_LAYERED)) {
      SetWindowLongPtr(hwnd, GWL_EXSTYLE, exStyle | WS_EX_LAYERED);
    }
    BYTE alpha = static_cast<BYTE>((value * 255) / 100);
    SetLayeredWindowAttributes(hwnd, 0, alpha, LWA_ALPHA);
  }
#elif defined(__linux__)
  if (testAttribute(Qt::WA_WState_Created)) {
    if (Display *dpy = sharedX11Display()) {
      const Window w = static_cast<Window>(winId());
      if (w) {
        const Atom atom = XInternAtom(dpy, "_NET_WM_WINDOW_OPACITY", False);
        const unsigned long alpha = static_cast<unsigned long>(
            opacity * static_cast<double>(0xFFFFFFFFUL));
        XChangeProperty(dpy, w, atom, XA_CARDINAL, 32, PropModeReplace,
                        reinterpret_cast<const unsigned char *>(&alpha), 1);
        XFlush(dpy);
      }
    }
  }
#endif
}

bool MainWindow::eventFilter(QObject *watched, QEvent *event) {
  if (watched == m_stackedWidget && event->type() == QEvent::Resize) {
    m_pageCorners->resize(m_stackedWidget->size());
  }

  QWidget *widget = qobject_cast<QWidget *>(watched);
  const bool ownWidget = widget && widget->window() == this;

#ifndef Q_OS_WIN
  // Frameless window: the OS provides neither a drag handle nor resize
  // borders, so implement them with the compositor's system move/resize
  // (works on Wayland and X11, including HiDPI and multi-monitor).
  if (ownWidget && event->type() == QEvent::MouseMove) {
    auto *mouseEvent = static_cast<QMouseEvent *>(event);
    updateEdgeCursor(
        edgesAt(mapFromGlobal(mouseEvent->globalPosition().toPoint())));
  } else if (ownWidget && event->type() == QEvent::MouseButtonPress) {
    auto *mouseEvent = static_cast<QMouseEvent *>(event);
    if (mouseEvent->button() == Qt::LeftButton) {
      const QPoint pos =
          mapFromGlobal(mouseEvent->globalPosition().toPoint());
      const Qt::Edges edges = edgesAt(pos);
      if (edges) {
        updateEdgeCursor(edges);
        if (QWindow *handle = windowHandle()) {
          handle->startSystemResize(edges);
          return true;
        }
      } else if (isDragArea(widget)) {
        if (QWindow *handle = windowHandle()) {
          handle->startSystemMove();
          return true;
        }
      }
    }
  } else if (widget == this &&
             (event->type() == QEvent::Leave ||
              event->type() == QEvent::Hide)) {
    updateEdgeCursor(Qt::Edges());
  }
#endif

  // The selected tab has nothing to do on a click, so it drags the window.
  // Not HTCAPTION in nativeEvent: that would take away its context menu.
  if (watched == m_tabBar && event->type() == QEvent::MouseButtonPress) {
    auto *mouseEvent = static_cast<QMouseEvent *>(event);
    if (mouseEvent->button() == Qt::LeftButton && windowHandle() &&
        m_tabBar->tabAt(mouseEvent->position().toPoint()) ==
            m_tabBar->currentIndex() &&
        windowHandle()->startSystemMove()) {
      return true;
    }
  }

  // Intercept key events from WebView to handle Alt+Number tab switching
  if (event->type() == QEvent::KeyPress && ownWidget) {
    QKeyEvent *keyEvent = static_cast<QKeyEvent *>(event);
    if (keyEvent->modifiers() & Qt::AltModifier) {
      int key = keyEvent->key();
      if (key >= Qt::Key_1 && key <= Qt::Key_9) {
        switchToResource(key - Qt::Key_1);
        return true; // Event handled, don't propagate to WebView
      }
    }
  }
  return QMainWindow::eventFilter(watched, event);
}

Qt::Edges MainWindow::edgesAt(const QPoint &pos) const {
  Qt::Edges edges;
  if (pos.x() <= RESIZE_MARGIN)
    edges |= Qt::LeftEdge;
  if (pos.x() >= width() - RESIZE_MARGIN)
    edges |= Qt::RightEdge;
  if (pos.y() <= RESIZE_MARGIN)
    edges |= Qt::TopEdge;
  if (pos.y() >= height() - RESIZE_MARGIN)
    edges |= Qt::BottomEdge;
  return edges;
}

bool MainWindow::isDragArea(QWidget *widget) const {
  if (!m_dragHandle || !widget)
    return false;
  if (widget != m_dragHandle && !m_dragHandle->isAncestorOf(widget))
    return false;
  // Interactive controls in the title bar must keep their normal behavior.
  for (QWidget *w = widget; w && w != m_dragHandle->parentWidget();
       w = w->parentWidget()) {
    if (qobject_cast<QAbstractButton *>(w) || qobject_cast<QTabBar *>(w))
      return false;
  }
  return true;
}

void MainWindow::updateEdgeCursor(Qt::Edges edges) {
  if (!edges) {
    if (m_edgeCursorActive) {
      QGuiApplication::restoreOverrideCursor();
      m_edgeCursorActive = false;
    }
    return;
  }

  const bool left = edges & Qt::LeftEdge;
  const bool right = edges & Qt::RightEdge;
  const bool top = edges & Qt::TopEdge;
  const bool bottom = edges & Qt::BottomEdge;

  Qt::CursorShape shape = Qt::ArrowCursor;
  if ((top && left) || (bottom && right))
    shape = Qt::SizeFDiagCursor;
  else if ((top && right) || (bottom && left))
    shape = Qt::SizeBDiagCursor;
  else if (left || right)
    shape = Qt::SizeHorCursor;
  else if (top || bottom)
    shape = Qt::SizeVerCursor;

  if (!m_edgeCursorActive) {
    QGuiApplication::setOverrideCursor(QCursor(shape));
    m_edgeCursorActive = true;
  } else if (QGuiApplication::overrideCursor() &&
             QGuiApplication::overrideCursor()->shape() != shape) {
    QGuiApplication::changeOverrideCursor(QCursor(shape));
  }
}

void MainWindow::keyPressEvent(QKeyEvent *event) {
  // Handle Alt + Number for tab switching
  if (event->modifiers() & Qt::AltModifier) {
    int key = event->key();
    if (key >= Qt::Key_1 && key <= Qt::Key_9) {
      switchToResource(key - Qt::Key_1);
      event->accept();
      return;
    }
  }
  QMainWindow::keyPressEvent(event);
}

void MainWindow::closeEvent(QCloseEvent *event) {
  if (AppConfig::instance()->getMinimizeToTray()) {
    hide();
    event->ignore();
  } else {
    saveState();
    event->accept();
    QApplication::quit();
  }
}

void MainWindow::changeEvent(QEvent *event) {
  QMainWindow::changeEvent(event);
  if (event->type() == QEvent::WindowStateChange) {
    if (isMinimized() && AppConfig::instance()->getMinimizeToTray()) {
      hide();
    }
  }
}

void MainWindow::paintEvent(QPaintEvent *) {
  const Theme::Colors &c = Theme::colors();
  QPainter painter(this);
  painter.setRenderHint(QPainter::Antialiasing);
  painter.setPen(c.border);
  painter.setBrush(c.frame);
  painter.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5),
                          WINDOW_RADIUS, WINDOW_RADIUS);
}

void MainWindow::resizeEvent(QResizeEvent *event) {
  QMainWindow::resizeEvent(event);
  fitTabs();
}

void MainWindow::showEvent(QShowEvent *event) {
  QMainWindow::showEvent(event);
  setOpacity(AppConfig::instance()->getWindowOpacity());
  if (m_webView)
    m_webView->setFocus(); // Not the first tab
}

void MainWindow::hideEvent(QHideEvent *event) {
  saveState();
  updateEdgeCursor(Qt::Edges());
  QMainWindow::hideEvent(event);
}

#ifdef Q_OS_WIN
bool MainWindow::nativeEvent(const QByteArray &eventType, void *message,
                             qintptr *result) {
  MSG *msg = static_cast<MSG *>(message);
  if (msg->message == WM_NCHITTEST) {
    if (isMaximized())
      return false;

    // Use ScreenToClient for physical→client conversion, then scale to logical.
    // lParam gives physical screen coords; mapFromGlobal expects logical coords,
    // so naive QPoint(GET_X_LPARAM, GET_Y_LPARAM) breaks on DPI != 100%.
    POINT pt = {GET_X_LPARAM(msg->lParam), GET_Y_LPARAM(msg->lParam)};
    ScreenToClient(reinterpret_cast<HWND>(winId()), &pt);
    qreal dpr = devicePixelRatioF();
    QPoint localPos(qRound(pt.x / dpr), qRound(pt.y / dpr));

    int w = width();
    int h = height();
    int margin = RESIZE_MARGIN;

    bool left = localPos.x() < margin;
    bool right = localPos.x() >= w - margin;
    bool top = localPos.y() < margin;
    bool bottom = localPos.y() >= h - margin;

    if (top && left) {
      *result = HTTOPLEFT;
      return true;
    }
    if (top && right) {
      *result = HTTOPRIGHT;
      return true;
    }
    if (bottom && left) {
      *result = HTBOTTOMLEFT;
      return true;
    }
    if (bottom && right) {
      *result = HTBOTTOMRIGHT;
      return true;
    }
    if (left) {
      *result = HTLEFT;
      return true;
    }
    if (right) {
      *result = HTRIGHT;
      return true;
    }
    if (top) {
      *result = HTTOP;
      return true;
    }
    if (bottom) {
      *result = HTBOTTOM;
      return true;
    }

    // Title bar (HTCAPTION)
    if (localPos.y() <= HEADER_HEIGHT) {
      QWidget *child = childAt(localPos);
      if (qobject_cast<QAbstractButton *>(child) ||
          qobject_cast<QTabBar *>(child)) {
        return false;
      }
      *result = HTCAPTION;
      return true;
    }
  }
  return QMainWindow::nativeEvent(eventType, message, result);
}
#endif

void MainWindow::onZoomChanged(const QString &resourceId, double zoomFactor) {
  // Silent in-memory update: no resourcesChanged signal, so per-tick zoom
  // does not rebuild the tab bar.
  ResourceManager::instance()->setResourceZoom(resourceId, zoomFactor);

  // Debounce: restart timer on every scroll tick; persist after 500ms idle
  if (m_saveTimer) {
    m_saveTimer->start();
  }
}
