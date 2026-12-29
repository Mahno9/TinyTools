#pragma once
#include "../models/WebResource.h"
#include <QPair>
#include <QUrl>
#include <QWebEnginePage>
#include <QWebEngineView>
#include <optional>

class QTimer;
class QWebEngineNewWindowRequest;

class WebViewContainer : public QWebEngineView {
  Q_OBJECT

public:
  explicit WebViewContainer(QWidget *parent = nullptr);

  void loadResource(const WebResource &resource);
  void insertText(const QString &text);
  void insertAltText(const QString &text);
  void reloadPage();
  bool isLoading() const;
  int progress() const { return m_progress; }

  QString getResourceId() const { return m_resourceId; }
  QUrl resourceUrl() const { return m_resourceUrl; }

signals:
  void pageLoaded(bool success);
  void siteIconChanged(const QString &resourceId, const QIcon &icon);
  void zoomChanged(const QString &resourceId, double zoomFactor);

protected:
  void showEvent(QShowEvent *event) override;
  void hideEvent(QHideEvent *event) override;
  void childEvent(QChildEvent *event) override;
  bool eventFilter(QObject *obj, QEvent *event) override;

private slots:
  void onLoadFinished(bool ok);
  void onNewWindowRequested(QWebEngineNewWindowRequest &request);
  void freezeIfIdle();
  void onRenderProcessTerminated(
      QWebEnginePage::RenderProcessTerminationStatus status, int exitCode);

private:
  void runOpenScript(bool alt, const QString &text);
  void showErrorPage(const QString &message);
  void wake();

  QTimer *m_freezeTimer = nullptr;
  // Open script request (alt, text) waiting for the page to load
  std::optional<QPair<bool, QString>> m_pendingOpen;
  bool m_hasLoadedOk = false;
  int m_crashCount = 0;
  int m_progress = 0;

  QString m_resourceId;
  QUrl m_resourceUrl;
};
