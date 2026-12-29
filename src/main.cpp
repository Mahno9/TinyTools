#include "app/Application.h"
#include "app/Constants.h"
#include "app/Logging.h"
#include <QApplication>
#include <QDebug>
#include <QStandardPaths>

#ifdef Q_OS_WIN
#include <QWinEventNotifier>
#include <windows.h>
#else
#include <QDir>
#include <QLockFile>
#endif

int main(int argc, char *argv[]) {
  // Identity must be set before QStandardPaths is used anywhere, otherwise
  // the settings/log/WebEngine paths silently depend on the exe file name.
  // Organization name is deliberately NOT set: it would change
  // AppDataLocation and orphan existing user settings.
  QCoreApplication::setApplicationName(Constants::APP_NAME);
  QCoreApplication::setApplicationVersion(Constants::APP_VERSION);

#ifdef Q_OS_WIN
  // Single instance: two copies would share one browser profile and one
  // settings.json. The named event is both the lock and the "show your
  // window" signal. Windows frees it with the process, so a crash cannot
  // leave a stale lock behind.
  const QString eventName =
      QString("Local\\%1-single-instance").arg(Constants::APP_NAME);
  const HANDLE showEvent = CreateEventW(
      nullptr, FALSE, FALSE,
      reinterpret_cast<const wchar_t *>(eventName.utf16()));
  if (showEvent && GetLastError() == ERROR_ALREADY_EXISTS) {
    AllowSetForegroundWindow(ASFW_ANY);
    SetEvent(showEvent);
    return 0;
  }
#endif

  const QString dataDir =
      QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);

#ifndef Q_OS_WIN
  // Single instance, see above. 0 = never stale by age; a lock left by a
  // crashed process is still detected by its PID.
  QDir().mkpath(dataDir);
  QLockFile instanceLock(dataDir + "/instance.lock");
  instanceLock.setStaleLockTime(0);
  if (!instanceLock.tryLock() &&
      instanceLock.error() == QLockFile::LockFailedError) {
    qWarning() << "TinyTools is already running";
    return 0;
  }
#endif

  Logging::init(dataDir + "/tinytools.log");

  qInfo() << "=== TinyTools" << Constants::APP_VERSION << "startup ===";

#ifdef __linux__
  // Use the X11/XWayland (xcb) QPA plugin by default when an X display is
  // available. Qt's Wayland plugin does not implement QWindow::setOpacity()
  // (window transparency), WindowStaysOnTopHint, or global window positioning.
  if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM") &&
      !qEnvironmentVariableIsEmpty("DISPLAY")) {
    qputenv("QT_QPA_PLATFORM", "xcb");
  }
#endif

  try {
    QApplication app(argc, argv);
    // The default Windows 10 style has no dark mode; Fusion follows the scheme.
    QApplication::setStyle("Fusion");
    // Tray application: keep running when all windows are closed/hidden.
    app.setQuitOnLastWindowClosed(false);

    Application application;
    application.initialize();

#ifdef Q_OS_WIN
    QWinEventNotifier showNotifier;
    if (showEvent) {
      QObject::connect(&showNotifier, &QWinEventNotifier::activated,
                       &application, &Application::showMainWindow);
      showNotifier.setHandle(showEvent);
      showNotifier.setEnabled(true);
    }
#endif

    const int result = app.exec();
    qInfo() << "Event loop ended with code" << result;
    Logging::shutdown();
    return result;
  } catch (const std::exception &e) {
    qCritical() << "FATAL: Unhandled exception in main():" << e.what();
    Logging::shutdown();
    return 1;
  } catch (...) {
    qCritical() << "FATAL: Unknown exception in main()";
    Logging::shutdown();
    return 1;
  }
}
