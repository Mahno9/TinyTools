#pragma once
#include <QMainWindow>
#include <QMap>
#include <QPointer>
#include <QTimer>

class WebViewContainer;
class ClipboardManager;
class QPushButton;
class QCloseEvent;
class QTabBar;
class QProgressBar;
class QStackedWidget;
class QEvent;

class MainWindow : public QMainWindow {
  Q_OBJECT

public:
  explicit MainWindow(ClipboardManager *clipboardManager,
                      QWidget *parent = nullptr);
  ~MainWindow();

  void showAndActivate();
  void insertClipboardText(bool useAltScript = false);
  void toggleAlwaysOnTop();
  void switchToResource(int index);
  void switchToResourceById(const QString &id);
  void reloadCurrentResource();

public slots:
  void onSettingsRequested();
  void refreshResources();

protected:
  bool eventFilter(QObject *watched, QEvent *event) override;
  void keyPressEvent(QKeyEvent *event) override;
  void closeEvent(QCloseEvent *event) override;
  void changeEvent(QEvent *event) override;
  void paintEvent(QPaintEvent *event) override;
  void resizeEvent(QResizeEvent *event) override;
  void showEvent(QShowEvent *event) override;
  void hideEvent(QHideEvent *event) override;
#ifdef Q_OS_WIN
  bool nativeEvent(const QByteArray &eventType, void *message,
                   qintptr *result) override;
#endif

private slots:
  void setOpacity(int value);
  void onTabChanged(int index);
  void updateProgress();
  void onIconChanged(const QString &resourceId, const QIcon &icon);
  void onZoomChanged(const QString &resourceId, double zoomFactor);
  void onTabContextMenuRequested(const QPoint &pos);
  void onResourceRemoved(const QString &resourceId);
  void onResourceUpdated(const QString &resourceId);

private:
  void setupUI();
  void setupWindowFlags(bool alwaysOnTop);
  void setupWebView();
  void applySettings();
  void loadCurrentResource();
  void saveState();
  void fitToScreen();
  void fitTabs();

  // Frameless window move/resize support (non-Windows platforms).
  Qt::Edges edgesAt(const QPoint &pos) const;
  bool isDragArea(QWidget *widget) const;
  void updateEdgeCursor(Qt::Edges edges);

  QPointer<ClipboardManager> m_clipboardManager;

  QWidget *m_dragHandle = nullptr;
  QStackedWidget *m_stackedWidget = nullptr;
  QMap<QString, WebViewContainer *> m_resourceViews;
  WebViewContainer *m_webView = nullptr;

  QPushButton *m_pinButton = nullptr;
  QPushButton *m_settingsButton = nullptr;
  QPushButton *m_closeButton = nullptr;
  QPushButton *m_minimizeButton = nullptr;
  QTabBar *m_tabBar = nullptr;
  QProgressBar *m_loadProgress = nullptr;
  QWidget *m_pageCorners = nullptr;

  QList<QString> m_tabResourceIds;
  QString m_currentResourceId;

  QAction *m_refreshAction = nullptr;
  QTimer *m_saveTimer = nullptr;

  // True while a resize cursor is installed as an application override.
  bool m_edgeCursorActive = false;

  static constexpr int RESIZE_MARGIN = 6;
};
