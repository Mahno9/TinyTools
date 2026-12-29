#include "HotkeyManager.h"
#include <QApplication>
#include <QDebug>
#include <QGuiApplication>

#ifdef _WIN32
#include <windows.h>
#endif

#ifdef __linux__
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QProcess>
#include <QRegularExpression>
#include <QSocketNotifier>
#include <QStandardPaths>

#include <X11/XKBlib.h>
#include <X11/Xlib.h>
#include <X11/keysym.h>
// Undefine Xlib macros that collide with Qt identifiers.
static constexpr int kX11KeyPress = KeyPress;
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

namespace {
bool g_x11GrabError = false;

int x11GrabErrorHandler(Display*, XErrorEvent* event) {
    if (event && event->error_code == BadAccess) {
        g_x11GrabError = true;
    }
    return 0;
}

QString gnomeBindingPath(HotkeyType::Type type) {
    switch (type) {
        case HotkeyType::MainToggle:
            return QStringLiteral(
                "/org/gnome/settings-daemon/plugins/media-keys/custom-keybindings/tinytools-main/");
        case HotkeyType::AlternativeToggle:
            return QStringLiteral(
                "/org/gnome/settings-daemon/plugins/media-keys/custom-keybindings/tinytools-alt/");
        default:
            return QString();
    }
}

// Normalize Cyrillic keys (Russian ЙЦУКЕН layout) to their physical Latin
// Qt::Key equivalents so hotkeys recorded in either layout work identically.
int normalizeRussianKeyToLatin(int key) {
    switch (key) {
        case 0x0419: case 0x0439: return Qt::Key_Q; // Й
        case 0x0426: case 0x0446: return Qt::Key_W; // Ц
        case 0x0423: case 0x0443: return Qt::Key_E; // У
        case 0x041A: case 0x043A: return Qt::Key_R; // К
        case 0x0415: case 0x0435: return Qt::Key_T; // Е
        case 0x041D: case 0x043D: return Qt::Key_Y; // Н
        case 0x0413: case 0x0433: return Qt::Key_U; // Г
        case 0x0428: case 0x0448: return Qt::Key_I; // Ш
        case 0x0429: case 0x0449: return Qt::Key_O; // Щ
        case 0x0417: case 0x0437: return Qt::Key_P; // З
        case 0x0425: case 0x0445: return Qt::Key_BracketLeft;  // Х
        case 0x042A: case 0x044A: return Qt::Key_BracketRight; // Ъ
        case 0x0424: case 0x0444: return Qt::Key_A; // Ф
        case 0x042B: case 0x044B: return Qt::Key_S; // Ы
        case 0x0412: case 0x0432: return Qt::Key_D; // В
        case 0x0410: case 0x0430: return Qt::Key_F; // А
        case 0x041F: case 0x043F: return Qt::Key_G; // П
        case 0x0420: case 0x0440: return Qt::Key_H; // Р
        case 0x041E: case 0x043E: return Qt::Key_J; // О
        case 0x041B: case 0x043B: return Qt::Key_K; // Л
        case 0x0414: case 0x0434: return Qt::Key_L; // Д
        case 0x0416: case 0x0436: return Qt::Key_Semicolon;  // Ж
        case 0x042D: case 0x044D: return Qt::Key_Apostrophe; // Э
        case 0x0401: case 0x0451: return Qt::Key_QuoteLeft;  // Ё
        case 0x042F: case 0x044F: return Qt::Key_Z; // Я
        case 0x0427: case 0x0447: return Qt::Key_X; // Ч
        case 0x0421: case 0x0441: return Qt::Key_C; // С
        case 0x041C: case 0x043C: return Qt::Key_V; // М
        case 0x0418: case 0x0438: return Qt::Key_B; // И
        case 0x0422: case 0x0442: return Qt::Key_N; // Т
        case 0x042C: case 0x044C: return Qt::Key_M; // Ь
        case 0x0411: case 0x0431: return Qt::Key_Comma;  // Б
        case 0x042E: case 0x044E: return Qt::Key_Period; // Ю
        default: return key;
    }
}

QString qtKeyToGtkKeyName(int rawKey) {
    const int key = normalizeRussianKeyToLatin(rawKey);
    if (key >= Qt::Key_A && key <= Qt::Key_Z) {
        return QString(QChar::fromLatin1('a' + (key - Qt::Key_A)));
    }
    if (key >= Qt::Key_0 && key <= Qt::Key_9) {
        return QString(QChar::fromLatin1('0' + (key - Qt::Key_0)));
    }
    if (key >= Qt::Key_F1 && key <= Qt::Key_F35) {
        return QStringLiteral("F%1").arg(key - Qt::Key_F1 + 1);
    }
    switch (key) {
        case Qt::Key_Space:        return QStringLiteral("space");
        case Qt::Key_Return:
        case Qt::Key_Enter:        return QStringLiteral("Return");
        case Qt::Key_Tab:
        case Qt::Key_Backtab:      return QStringLiteral("Tab");
        case Qt::Key_Backspace:    return QStringLiteral("BackSpace");
        case Qt::Key_Delete:       return QStringLiteral("Delete");
        case Qt::Key_Insert:       return QStringLiteral("Insert");
        case Qt::Key_Home:         return QStringLiteral("Home");
        case Qt::Key_End:          return QStringLiteral("End");
        case Qt::Key_PageUp:       return QStringLiteral("Page_Up");
        case Qt::Key_PageDown:     return QStringLiteral("Page_Down");
        case Qt::Key_Left:         return QStringLiteral("Left");
        case Qt::Key_Right:        return QStringLiteral("Right");
        case Qt::Key_Up:           return QStringLiteral("Up");
        case Qt::Key_Down:         return QStringLiteral("Down");
        case Qt::Key_Escape:       return QStringLiteral("Escape");
        case Qt::Key_QuoteLeft:
        case Qt::Key_AsciiTilde:   return QStringLiteral("grave");
        case Qt::Key_Minus:
        case Qt::Key_Underscore:   return QStringLiteral("minus");
        case Qt::Key_Equal:
        case Qt::Key_Plus:         return QStringLiteral("equal");
        case Qt::Key_BracketLeft:
        case Qt::Key_BraceLeft:    return QStringLiteral("bracketleft");
        case Qt::Key_BracketRight:
        case Qt::Key_BraceRight:   return QStringLiteral("bracketright");
        case Qt::Key_Backslash:
        case Qt::Key_Bar:          return QStringLiteral("backslash");
        case Qt::Key_Semicolon:
        case Qt::Key_Colon:        return QStringLiteral("semicolon");
        case Qt::Key_Apostrophe:
        case Qt::Key_QuoteDbl:     return QStringLiteral("apostrophe");
        case Qt::Key_Comma:
        case Qt::Key_Less:         return QStringLiteral("comma");
        case Qt::Key_Period:
        case Qt::Key_Greater:      return QStringLiteral("period");
        case Qt::Key_Slash:
        case Qt::Key_Question:     return QStringLiteral("slash");
        default:                   return QString();
    }
}

QString toGtkAccelerator(int key, Qt::KeyboardModifiers modifiers) {
    const QString keyName = qtKeyToGtkKeyName(key);
    if (keyName.isEmpty()) {
        return QString();
    }
    QString accel;
    if (modifiers & Qt::ControlModifier) accel += QStringLiteral("<Control>");
    if (modifiers & Qt::AltModifier)     accel += QStringLiteral("<Alt>");
    if (modifiers & Qt::ShiftModifier)   accel += QStringLiteral("<Shift>");
    if (modifiers & Qt::MetaModifier)    accel += QStringLiteral("<Super>");
    accel += keyName;
    return accel;
}

KeySym qtKeyToX11KeySym(int rawKey) {
    const int key = normalizeRussianKeyToLatin(rawKey);
    if (key >= Qt::Key_A && key <= Qt::Key_Z) {
        return XK_a + (key - Qt::Key_A);
    }
    if (key >= Qt::Key_0 && key <= Qt::Key_9) {
        return XK_0 + (key - Qt::Key_0);
    }
    if (key >= Qt::Key_F1 && key <= Qt::Key_F35) {
        return XK_F1 + (key - Qt::Key_F1);
    }
    switch (key) {
        case Qt::Key_Space:        return XK_space;
        case Qt::Key_Return:
        case Qt::Key_Enter:        return XK_Return;
        case Qt::Key_Tab:
        case Qt::Key_Backtab:      return XK_Tab;
        case Qt::Key_Backspace:    return XK_BackSpace;
        case Qt::Key_Delete:       return XK_Delete;
        case Qt::Key_Insert:       return XK_Insert;
        case Qt::Key_Home:         return XK_Home;
        case Qt::Key_End:          return XK_End;
        case Qt::Key_PageUp:       return XK_Page_Up;
        case Qt::Key_PageDown:     return XK_Page_Down;
        case Qt::Key_Left:         return XK_Left;
        case Qt::Key_Right:        return XK_Right;
        case Qt::Key_Up:           return XK_Up;
        case Qt::Key_Down:         return XK_Down;
        case Qt::Key_Escape:       return XK_Escape;
        case Qt::Key_QuoteLeft:
        case Qt::Key_AsciiTilde:   return XK_grave;
        case Qt::Key_Minus:
        case Qt::Key_Underscore:   return XK_minus;
        case Qt::Key_Equal:
        case Qt::Key_Plus:         return XK_equal;
        case Qt::Key_BracketLeft:
        case Qt::Key_BraceLeft:    return XK_bracketleft;
        case Qt::Key_BracketRight:
        case Qt::Key_BraceRight:   return XK_bracketright;
        case Qt::Key_Backslash:
        case Qt::Key_Bar:          return XK_backslash;
        case Qt::Key_Semicolon:
        case Qt::Key_Colon:        return XK_semicolon;
        case Qt::Key_Apostrophe:
        case Qt::Key_QuoteDbl:     return XK_apostrophe;
        case Qt::Key_Comma:
        case Qt::Key_Less:         return XK_comma;
        case Qt::Key_Period:
        case Qt::Key_Greater:      return XK_period;
        case Qt::Key_Slash:
        case Qt::Key_Question:     return XK_slash;
        default:                   return NoSymbol;
    }
}

unsigned int qtModsToX11Mask(Qt::KeyboardModifiers modifiers) {
    unsigned int mask = 0;
    if (modifiers & Qt::ControlModifier) mask |= ControlMask;
    if (modifiers & Qt::AltModifier)     mask |= Mod1Mask;
    if (modifiers & Qt::ShiftModifier)   mask |= ShiftMask;
    if (modifiers & Qt::MetaModifier)    mask |= Mod4Mask;
    return mask;
}

bool runGsettings(const QStringList& args, QString* stdoutOut = nullptr) {
    QProcess proc;
    proc.start(QStringLiteral("gsettings"), args);
    if (!proc.waitForFinished(3000) || proc.exitStatus() != QProcess::NormalExit ||
        proc.exitCode() != 0) {
        return false;
    }
    if (stdoutOut) {
        *stdoutOut = QString::fromUtf8(proc.readAllStandardOutput()).trimmed();
    }
    return true;
}

QStringList getGnomeCustomKeybindingList() {
    QString output;
    if (!runGsettings({QStringLiteral("get"),
                       QStringLiteral("org.gnome.settings-daemon.plugins.media-keys"),
                       QStringLiteral("custom-keybindings")},
                      &output)) {
        return {};
    }
    QStringList paths;
    QRegularExpression re(QStringLiteral("'([^']+)'"));
    auto it = re.globalMatch(output);
    while (it.hasNext()) {
        paths.append(it.next().captured(1));
    }
    return paths;
}

bool setGnomeCustomKeybindingList(const QStringList& paths) {
    QString formatted;
    if (paths.isEmpty()) {
        formatted = QStringLiteral("@as []");
    } else {
        QStringList quoted;
        for (const QString& p : paths) {
            quoted.append(QStringLiteral("'%1'").arg(p));
        }
        formatted = QStringLiteral("[%1]").arg(quoted.join(QStringLiteral(", ")));
    }
    return runGsettings({QStringLiteral("set"),
                         QStringLiteral("org.gnome.settings-daemon.plugins.media-keys"),
                         QStringLiteral("custom-keybindings"),
                         formatted});
}
} // namespace
#endif

int HotkeyManager::s_hotkeyIdCounter = 0;
HotkeyManager* HotkeyManager::s_instance = nullptr;

HotkeyManager* HotkeyManager::instance() {
    return s_instance;
}

HotkeyManager::HotkeyManager(QObject* parent)
    : QObject(parent)
    , m_enabled(true)
{
    s_instance = this;
    m_hotkeys[HotkeyType::MainToggle] = {0, 0, Qt::NoModifier, false};
    m_hotkeys[HotkeyType::AlternativeToggle] = {0, 0, Qt::NoModifier, false};

    qApp->installNativeEventFilter(this);

#ifdef __linux__
    // Do not touch desktop services or X11 display when running unit tests
    // under the offscreen platform plugin.
    if (QGuiApplication::platformName() != QLatin1String("offscreen")) {
        QDBusConnection bus = QDBusConnection::sessionBus();
        if (bus.isConnected()) {
            bus.registerService(QStringLiteral("com.tinytools.App"));
            bus.registerObject(QStringLiteral("/com/tinytools/HotkeyManager"),
                               this,
                               QDBusConnection::ExportScriptableSlots);

            if (bus.interface() &&
                bus.interface()->isServiceRegistered(
                    QStringLiteral("org.gnome.SettingsDaemon.MediaKeys")) &&
                !QStandardPaths::findExecutable(QStringLiteral("gsettings")).isEmpty()) {
                m_useGnomeMediaKeys = true;
            }
        }

        if (!m_useGnomeMediaKeys) {
            Display* dpy = XOpenDisplay(nullptr);
            if (dpy) {
                m_x11Display = dpy;
                m_x11Notifier = new QSocketNotifier(
                    ConnectionNumber(dpy), QSocketNotifier::Read, this);
                connect(m_x11Notifier,
                        &QSocketNotifier::activated,
                        this,
                        &HotkeyManager::onX11Event);
            }
        }
    }
#endif
}

HotkeyManager::~HotkeyManager() {
    unregisterAll();
    qApp->removeNativeEventFilter(this);

#ifdef __linux__
    if (m_x11Notifier) {
        m_x11Notifier->setEnabled(false);
        delete m_x11Notifier;
        m_x11Notifier = nullptr;
    }
    if (m_x11Display) {
        XCloseDisplay(static_cast<Display*>(m_x11Display));
        m_x11Display = nullptr;
    }
    if (QGuiApplication::platformName() != QLatin1String("offscreen")) {
        QDBusConnection bus = QDBusConnection::sessionBus();
        if (bus.isConnected()) {
            bus.unregisterObject(QStringLiteral("/com/tinytools/HotkeyManager"));
            bus.unregisterService(QStringLiteral("com.tinytools.App"));
        }
    }
#endif

    if (s_instance == this) {
        s_instance = nullptr;
    }
}

bool HotkeyManager::unregisterHotkeyInternal(HotkeyType::Type type,
                                             const HotkeyManager::HotkeyData& hotkey) {
#ifdef _WIN32
    Q_UNUSED(type);
    // NULL HWND: thread-associated hotkey, matches how it was registered.
    if (UnregisterHotKey(nullptr, hotkey.id)) {
        return true;
    }
    DWORD error = GetLastError();
    // 1419 = hotkey is not registered - fine when cleaning up.
    if (error == 1419) {
        return true;
    }
    qWarning() << "Failed to unregister hotkey, Windows error:" << error;
    return false;
#elif defined(__linux__)
    if (QGuiApplication::platformName() == QLatin1String("offscreen")) {
        return true;
    }

    if (m_useGnomeMediaKeys) {
        const QString path = gnomeBindingPath(type);
        if (path.isEmpty()) {
            return false;
        }
        const QString schemaWithPath = QStringLiteral(
            "org.gnome.settings-daemon.plugins.media-keys.custom-keybinding:%1").arg(path);
        runGsettings({QStringLiteral("set"),
                      schemaWithPath,
                      QStringLiteral("binding"),
                      QStringLiteral("''")});
        QStringList paths = getGnomeCustomKeybindingList();
        if (paths.removeAll(path) > 0) {
            setGnomeCustomKeybindingList(paths);
        }
        return true;
    }

    if (m_x11Display) {
        Display* dpy = static_cast<Display*>(m_x11Display);
        const KeySym keysym = qtKeyToX11KeySym(hotkey.key);
        if (keysym == NoSymbol) {
            return false;
        }
        const KeyCode keycode = XKeysymToKeycode(dpy, keysym);
        if (keycode == 0) {
            return false;
        }
        const unsigned int mods = qtModsToX11Mask(hotkey.modifiers);
        const Window root = DefaultRootWindow(dpy);
        const unsigned int lockMasks[] = {0, Mod2Mask, LockMask, Mod2Mask | LockMask};
        for (unsigned int lock : lockMasks) {
            XUngrabKey(dpy, keycode, mods | lock, root);
        }
        XSync(dpy, False);
        return true;
    }

    return false;
#else
    Q_UNUSED(type);
    Q_UNUSED(hotkey);
    return false;
#endif
}

HotkeyManager::HotkeyData* HotkeyManager::getHotkeyData(HotkeyType::Type type) {
    auto it = m_hotkeys.find(type);
    if (it == m_hotkeys.end()) {
        return nullptr;
    }
    return &it.value();
}

const HotkeyManager::HotkeyData* HotkeyManager::getHotkeyData(HotkeyType::Type type) const {
    auto it = m_hotkeys.find(type);
    if (it == m_hotkeys.end()) {
        return nullptr;
    }
    return &it.value();
}

bool HotkeyManager::registerPlatformHotkey(HotkeyType::Type type,
                                           HotkeyData& hotkey,
                                           int key,
                                           Qt::KeyboardModifiers modifiers) {
#ifdef _WIN32
    const UINT vkCode = static_cast<UINT>(toVirtualKey(key));
    if (vkCode == 0) {
        qWarning() << "Key cannot be used as a global hotkey:" << QKeySequence(key | modifiers).toString();
        return false;
    }
    UINT modifiersCode = 0;
    if (modifiers & Qt::ControlModifier) modifiersCode |= MOD_CONTROL;
    if (modifiers & Qt::AltModifier)     modifiersCode |= MOD_ALT;
    if (modifiers & Qt::ShiftModifier)   modifiersCode |= MOD_SHIFT;
    if (modifiers & Qt::MetaModifier)    modifiersCode |= MOD_WIN;

    // NULL HWND: thread-associated hotkey - WM_HOTKEY is posted to the UI
    // thread's message queue regardless of which window is active, which is
    // more reliable than binding to a specific (potentially transient) HWND.
    hotkey.id = ++s_hotkeyIdCounter;

    if (RegisterHotKey(nullptr, hotkey.id, modifiersCode, vkCode)) {
        hotkey.key = key;
        hotkey.modifiers = modifiers;
        hotkey.registered = true;
        qInfo() << "Registered hotkey:" << HotkeyType::toDisplayName(type)
                << "as:" << QKeySequence(key | modifiers).toString();
        return true;
    }

    DWORD error = GetLastError();
    qCritical() << "RegisterHotKey failed for"
                << QKeySequence(key | modifiers).toString() << "- error:" << error
                << (error == 1409 ? "(already registered by another application)" : "");
    return false;
#elif defined(__linux__)
    if (key == 0 || modifiers == Qt::NoModifier) {
        return false;
    }

    // Reject duplicate registration across our own hotkey slots.
    for (auto it = m_hotkeys.constBegin(); it != m_hotkeys.constEnd(); ++it) {
        if (it.key() != type && it.value().registered &&
            it.value().key == key && it.value().modifiers == modifiers) {
            return false;
        }
    }

    if (QGuiApplication::platformName() == QLatin1String("offscreen")) {
        hotkey.id = ++s_hotkeyIdCounter;
        hotkey.key = key;
        hotkey.modifiers = modifiers;
        hotkey.registered = true;
        return true;
    }

    if (m_useGnomeMediaKeys) {
        const QString accel = toGtkAccelerator(key, modifiers);
        const QString path = gnomeBindingPath(type);
        if (accel.isEmpty() || path.isEmpty()) {
            qWarning() << "Unsupported hotkey combination for GNOME:" << key << modifiers;
            return false;
        }

        const QString schemaWithPath = QStringLiteral(
            "org.gnome.settings-daemon.plugins.media-keys.custom-keybinding:%1").arg(path);
        const QString name = QStringLiteral("TinyTools %1").arg(HotkeyType::toDisplayName(type));
        const QString command = QStringLiteral(
            "dbus-send --session --type=method_call --dest=com.tinytools.App "
            "/com/tinytools/HotkeyManager com.tinytools.HotkeyManager.triggerHotkey int32:%1")
            .arg(static_cast<int>(type));

        if (!runGsettings({QStringLiteral("set"), schemaWithPath, QStringLiteral("name"), name}) ||
            !runGsettings({QStringLiteral("set"), schemaWithPath, QStringLiteral("command"), command}) ||
            !runGsettings({QStringLiteral("set"), schemaWithPath, QStringLiteral("binding"), accel})) {
            qCritical() << "Failed to configure GNOME custom keybinding for" << accel;
            return false;
        }

        QStringList paths = getGnomeCustomKeybindingList();
        if (!paths.contains(path)) {
            paths.append(path);
            if (!setGnomeCustomKeybindingList(paths)) {
                qCritical() << "Failed to register GNOME custom keybinding path" << path;
                return false;
            }
        }

        hotkey.id = ++s_hotkeyIdCounter;
        hotkey.key = normalizeRussianKeyToLatin(key);
        hotkey.modifiers = modifiers;
        hotkey.registered = true;
        qInfo() << "Registered GNOME hotkey:" << HotkeyType::toDisplayName(type)
                << "as:" << accel;
        return true;
    }

    if (m_x11Display) {
        Display* dpy = static_cast<Display*>(m_x11Display);
        const KeySym keysym = qtKeyToX11KeySym(key);
        if (keysym == NoSymbol) {
            qWarning() << "Unsupported X11 hotkey key:" << key;
            return false;
        }
        const KeyCode keycode = XKeysymToKeycode(dpy, keysym);
        if (keycode == 0) {
            qWarning() << "No X11 keycode for keysym:" << keysym;
            return false;
        }

        const unsigned int mods = qtModsToX11Mask(modifiers);
        const Window root = DefaultRootWindow(dpy);
        const unsigned int lockMasks[] = {0, Mod2Mask, LockMask, Mod2Mask | LockMask};

        g_x11GrabError = false;
        auto prevHandler = XSetErrorHandler(x11GrabErrorHandler);

        for (unsigned int lock : lockMasks) {
            XGrabKey(dpy, keycode, mods | lock, root, False, GrabModeAsync, GrabModeAsync);
        }
        XSync(dpy, False);
        XSetErrorHandler(prevHandler);

        if (g_x11GrabError) {
            for (unsigned int lock : lockMasks) {
                XUngrabKey(dpy, keycode, mods | lock, root);
            }
            XSync(dpy, False);
            qCritical() << "XGrabKey failed (already grabbed by another application):"
                        << QKeySequence(key | modifiers).toString();
            return false;
        }

        hotkey.id = ++s_hotkeyIdCounter;
        hotkey.key = normalizeRussianKeyToLatin(key);
        hotkey.modifiers = modifiers;
        hotkey.registered = true;
        qInfo() << "Registered X11 hotkey:" << HotkeyType::toDisplayName(type)
                << "as:" << QKeySequence(hotkey.key | modifiers).toString();
        return true;
    }

    qWarning() << "No supported hotkey backend available on this Linux session";
    return false;
#else
    Q_UNUSED(type);
    Q_UNUSED(hotkey);
    Q_UNUSED(key);
    Q_UNUSED(modifiers);
    qWarning() << "Hotkey registration not supported on this platform";
    return false;
#endif
}

bool HotkeyManager::registerHotkey(HotkeyType::Type type, int key, Qt::KeyboardModifiers modifiers) {
    HotkeyData* hotkey = getHotkeyData(type);
    if (!hotkey) {
        qWarning() << "Invalid hotkey type:" << type;
        return false;
    }

    if (hotkey->registered) {
        if (m_enabled) {
            unregisterHotkeyInternal(type, *hotkey);
        }
        hotkey->registered = false;
    }

    if (!m_enabled) {
        if (key == 0 || modifiers == Qt::NoModifier) {
            return false;
        }
        hotkey->id = ++s_hotkeyIdCounter;
#ifdef __linux__
        hotkey->key = normalizeRussianKeyToLatin(key);
#else
        hotkey->key = key;
#endif
        hotkey->modifiers = modifiers;
        hotkey->registered = true;
        return true;
    }

    return registerPlatformHotkey(type, *hotkey, key, modifiers);
}

bool HotkeyManager::unregisterHotkey(HotkeyType::Type type) {
    HotkeyData* hotkey = getHotkeyData(type);
    if (!hotkey) {
        qWarning() << "Hotkey type not found:" << type;
        return false;
    }

    if (!hotkey->registered) {
        return true;
    }

    bool result = true;
    if (m_enabled) {
        result = unregisterHotkeyInternal(type, *hotkey);
    }
    hotkey->registered = false;
    return result;
}

void HotkeyManager::unregisterAll() {
    for (auto it = m_hotkeys.begin(); it != m_hotkeys.end(); ++it) {
        if (it.value().registered) {
            if (m_enabled) {
                unregisterHotkeyInternal(it.key(), it.value());
            }
            it.value().registered = false;
        }
    }
}

bool HotkeyManager::updateHotkey(HotkeyType::Type type, int key, Qt::KeyboardModifiers modifiers) {
    HotkeyData* hotkey = getHotkeyData(type);
    if (!hotkey) {
        qWarning() << "Hotkey type not found:" << type;
        return false;
    }

#ifdef __linux__
    const int normalizedKey = normalizeRussianKeyToLatin(key);
#else
    const int normalizedKey = key;
#endif

    // Unchanged and still registered: nothing to do. This keeps unrelated
    // config saves (e.g. window geometry) from churning global hotkeys.
    if (hotkey->registered && hotkey->key == normalizedKey && hotkey->modifiers == modifiers) {
        return true;
    }

    unregisterHotkey(type);
    return registerHotkey(type, normalizedKey, modifiers);
}

bool HotkeyManager::isHotkeyRegistered(HotkeyType::Type type) const {
    const HotkeyData* hotkey = getHotkeyData(type);
    return hotkey && hotkey->registered;
}

int HotkeyManager::getHotkeyKey(HotkeyType::Type type) const {
    const HotkeyData* hotkey = getHotkeyData(type);
    return hotkey ? hotkey->key : 0;
}

Qt::KeyboardModifiers HotkeyManager::getHotkeyModifiers(HotkeyType::Type type) const {
    const HotkeyData* hotkey = getHotkeyData(type);
    return hotkey ? hotkey->modifiers : Qt::NoModifier;
}

int HotkeyManager::toVirtualKey(int key) {
#ifdef _WIN32
    if ((key >= Qt::Key_A && key <= Qt::Key_Z) || (key >= Qt::Key_0 && key <= Qt::Key_9)) {
        return key; // Same values as the Windows codes
    }
    if (key >= Qt::Key_F1 && key <= Qt::Key_F24) {
        return VK_F1 + (key - Qt::Key_F1);
    }
    switch (key) {
        case Qt::Key_Space:        return VK_SPACE;
        case Qt::Key_Return:
        case Qt::Key_Enter:        return VK_RETURN;
        case Qt::Key_Tab:
        case Qt::Key_Backtab:      return VK_TAB;
        case Qt::Key_Backspace:    return VK_BACK;
        case Qt::Key_Escape:       return VK_ESCAPE;
        case Qt::Key_Insert:       return VK_INSERT;
        case Qt::Key_Delete:       return VK_DELETE;
        case Qt::Key_Home:         return VK_HOME;
        case Qt::Key_End:          return VK_END;
        case Qt::Key_PageUp:       return VK_PRIOR;
        case Qt::Key_PageDown:     return VK_NEXT;
        case Qt::Key_Left:         return VK_LEFT;
        case Qt::Key_Right:        return VK_RIGHT;
        case Qt::Key_Up:           return VK_UP;
        case Qt::Key_Down:         return VK_DOWN;
        case Qt::Key_Pause:        return VK_PAUSE;
        case Qt::Key_Print:        return VK_SNAPSHOT;
        // Punctuation by US key position: the codes are layout-dependent.
        case Qt::Key_QuoteLeft:    return VK_OEM_3;
        case Qt::Key_Minus:        return VK_OEM_MINUS;
        case Qt::Key_Equal:        return VK_OEM_PLUS;
        case Qt::Key_BracketLeft:  return VK_OEM_4;
        case Qt::Key_BracketRight: return VK_OEM_6;
        case Qt::Key_Backslash:    return VK_OEM_5;
        case Qt::Key_Semicolon:    return VK_OEM_1;
        case Qt::Key_Apostrophe:   return VK_OEM_7;
        case Qt::Key_Comma:        return VK_OEM_COMMA;
        case Qt::Key_Period:       return VK_OEM_PERIOD;
        case Qt::Key_Slash:        return VK_OEM_2;
        default:                   return 0;
    }
#else
    return key;
#endif
}

void HotkeyManager::setEnabled(bool enabled) {
    if (m_enabled == enabled) {
        return;
    }

    if (!enabled) {
        for (auto it = m_hotkeys.begin(); it != m_hotkeys.end(); ++it) {
            if (it.value().registered) {
                unregisterHotkeyInternal(it.key(), it.value());
            }
        }
        m_enabled = false;
    } else {
        m_enabled = true;
        for (auto it = m_hotkeys.begin(); it != m_hotkeys.end(); ++it) {
            if (it.value().registered) {
                const int key = it.value().key;
                const Qt::KeyboardModifiers mods = it.value().modifiers;
                it.value().registered = false;
                registerPlatformHotkey(it.key(), it.value(), key, mods);
            }
        }
    }
}

void HotkeyManager::triggerHotkey(int type) {
    if (!m_enabled) {
        return;
    }
    if (type < 0 || type >= HotkeyType::Count) {
        return;
    }
    const HotkeyType::Type hkType = static_cast<HotkeyType::Type>(type);
    const HotkeyData* hotkey = getHotkeyData(hkType);
    if (hotkey && hotkey->registered) {
        emit hotkeyPressed(hkType);
    }
}

void HotkeyManager::onX11Event() {
#ifdef __linux__
    if (!m_x11Display) {
        return;
    }
    Display* dpy = static_cast<Display*>(m_x11Display);
    while (XPending(dpy) > 0) {
        XEvent ev;
        XNextEvent(dpy, &ev);
        if (ev.type == kX11KeyPress && m_enabled) {
            const unsigned int relevantMods =
                ev.xkey.state & (ControlMask | Mod1Mask | ShiftMask | Mod4Mask);
            for (auto it = m_hotkeys.constBegin(); it != m_hotkeys.constEnd(); ++it) {
                const HotkeyData& hotkey = it.value();
                if (!hotkey.registered) {
                    continue;
                }
                const KeySym keysym = qtKeyToX11KeySym(hotkey.key);
                const KeyCode expectedCode = XKeysymToKeycode(dpy, keysym);
                const unsigned int expectedMods = qtModsToX11Mask(hotkey.modifiers);
                if (ev.xkey.keycode == expectedCode && relevantMods == expectedMods) {
                    emit hotkeyPressed(it.key());
                    break;
                }
            }
        }
    }
#endif
}

bool HotkeyManager::nativeEventFilter(const QByteArray& eventType,
                                       void* message,
                                       qintptr* result) {
    Q_UNUSED(result);
#ifdef _WIN32
    if (eventType == "windows_generic_MSG" && m_enabled) {
        MSG* msg = static_cast<MSG*>(message);

        if (msg->message == WM_HOTKEY) {
            for (auto it = m_hotkeys.constBegin(); it != m_hotkeys.constEnd(); ++it) {
                const HotkeyData& hotkey = it.value();
                if (hotkey.registered && msg->wParam == static_cast<WPARAM>(hotkey.id)) {
                    emit hotkeyPressed(it.key());
                    return true;
                }
            }
        }
    }
#else
    Q_UNUSED(eventType);
    Q_UNUSED(message);
#endif

    return false;
}
