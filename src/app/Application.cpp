#include "Application.h"
#include "../core/ClipboardManager.h"
#include "../core/HotkeyManager.h"
#include "../models/AppConfig.h"
#include "../models/ResourceManager.h"
#include "../models/WebResource.h"
#include "../tray/TrayIcon.h"
#include "../ui/MainWindow.h"
#include "../ui/Theme.h"
#include <QApplication>
#include <QDebug>
#include <QStyleHints>

Application::Application(QObject *parent) : QObject(parent) {}

Application::~Application() {
  // Delete MainWindow first: its WebViewContainers/QWebEnginePages must be gone
  // before QApplication (later) destroys the WebEngine profile (its child).
  delete m_mainWindow.data();
  // Explicitly delete singletons while QApplication is still alive.
  ResourceManager::cleanupInstance();
  AppConfig::cleanupInstance();
}

void Application::initialize() {
  if (!AppConfig::instance()->load()) {
    qWarning() << "Failed to load configuration - using defaults";
  }

  ResourceManager::instance()->loadFromConfig();

  // Before any view exists: pages pick the scheme up when they are created.
  QGuiApplication::styleHints()->setColorScheme(
      AppConfig::instance()->getTheme());
  Theme::install();

  setupComponents();
  connectSignals();

  if (AppConfig::instance()->getShowWindowOnStartup()) {
    m_mainWindow->show();
  } else {
    m_mainWindow->hide();
  }

  qInfo() << "Application initialized,"
          << ResourceManager::instance()->getResourceCount() << "resources";
}

void Application::setupComponents() {
  m_clipboardManager = new ClipboardManager(this);
  m_hotkeyManager = new HotkeyManager(this);

  m_mainWindow = new MainWindow(m_clipboardManager, nullptr);

  m_trayIcon = new TrayIcon(m_mainWindow, this);
  m_trayIcon->show();

  // Register hotkeys after the tray icon exists so failures can be reported
  // to the user, not just the log.
  notifyHotkeyFailures(registerAllHotkeys());
}

void Application::connectSignals() {
  connect(m_hotkeyManager, &HotkeyManager::hotkeyPressed, this,
          &Application::onHotkeyPressed);

  connect(AppConfig::instance(), &AppConfig::settingsChanged, this,
          &Application::onSettingsChanged, Qt::UniqueConnection);
}

QStringList Application::registerAllHotkeys() {
  QStringList failed;
  for (int i = 0; i < HotkeyType::Count; ++i) {
    HotkeyType::Type type = static_cast<HotkeyType::Type>(i);

    int key = AppConfig::instance()->getHotkeyKey(type);
    Qt::KeyboardModifiers modifiers =
        AppConfig::instance()->getHotkeyModifiers(type);

    if (!m_hotkeyManager->registerHotkey(type, key, modifiers)) {
      failed << QString("%1 (%2)")
                    .arg(HotkeyType::toDisplayName(type),
                         QKeySequence(key | modifiers).toString());
    }
  }
  return failed;
}

QStringList Application::updateAllHotkeys() {
  QStringList failed;
  for (int i = 0; i < HotkeyType::Count; ++i) {
    HotkeyType::Type type = static_cast<HotkeyType::Type>(i);

    int key = AppConfig::instance()->getHotkeyKey(type);
    Qt::KeyboardModifiers modifiers =
        AppConfig::instance()->getHotkeyModifiers(type);

    if (!m_hotkeyManager->updateHotkey(type, key, modifiers)) {
      failed << QString("%1 (%2)")
                    .arg(HotkeyType::toDisplayName(type),
                         QKeySequence(key | modifiers).toString());
    }
  }
  return failed;
}

void Application::notifyHotkeyFailures(const QStringList &failed) {
  // Runs after every config save, so report the same failure only once.
  if (failed == m_reportedHotkeyFailures) {
    return;
  }
  m_reportedHotkeyFailures = failed;
  if (failed.isEmpty() || !m_trayIcon) {
    return;
  }
  m_trayIcon->showNotification(
      tr("Hotkey not available"),
      tr("Failed to register: %1. The combination may be taken by another "
         "application - change it in Settings.")
          .arg(failed.join(", ")));
}

void Application::onHotkeyPressed(int type) {
  if (!m_mainWindow || QApplication::activeModalWidget()) {
    return;
  }

  // Toggle behavior: hide the window only if the user is working in it.
  // Otherwise bring it forward and run the resource script.
  const bool wasOpen =
      m_mainWindow->isVisible() && !m_mainWindow->isMinimized();
  if (wasOpen && m_mainWindow->isActiveWindow()) {
    m_mainWindow->hide();
    return;
  }

  m_mainWindow->showAndActivate();

  // Startup behavior: switch to the default tab if configured. A window that
  // was already open keeps the tab the user sees.
  if (!wasOpen &&
      ResourceManager::instance()->getStartupMode() ==
      ResourceManager::SelectedResource) {
    m_mainWindow->switchToResourceById(
        ResourceManager::instance()->getDefaultResourceId());
  }

  switch (static_cast<HotkeyType::Type>(type)) {
  case HotkeyType::MainToggle:
    m_mainWindow->insertClipboardText(false /* Use Main Script */);
    break;
  case HotkeyType::AlternativeToggle:
    m_mainWindow->insertClipboardText(true /* Use Alt Script */);
    break;
  default:
    qWarning() << "Unknown hotkey type:" << type;
    break;
  }
}

void Application::onSettingsChanged() {
  // No-op when unchanged, otherwise emits colorSchemeChanged.
  QGuiApplication::styleHints()->setColorScheme(
      AppConfig::instance()->getTheme());
  if (m_hotkeyManager) {
    // No-op for hotkeys that did not change (updateHotkey checks), so
    // geometry-only saves do not churn global hotkey registration.
    notifyHotkeyFailures(updateAllHotkeys());
  }
}

void Application::showMainWindow() {
  if (m_mainWindow) {
    m_mainWindow->showAndActivate();
  }
}
