#pragma once
#include <QAbstractNativeEventFilter>
#include <QKeySequence>
#include <QMap>
#include <QObject>

namespace HotkeyType {
    enum Type {
        MainToggle = 0,
        AlternativeToggle,
        Count
    };

    inline const char* toString(Type type) {
        switch (type) {
            case MainToggle: return "mainToggleHotkey";
            case AlternativeToggle: return "alternativeToggleHotkey";
            default: return "unknown";
        }
    }

    inline const char* toDisplayName(Type type) {
        switch (type) {
            case MainToggle: return "Main Toggle";
            case AlternativeToggle: return "Alternative Toggle";
            default: return "Unknown";
        }
    }
}

class HotkeyManager : public QObject, public QAbstractNativeEventFilter {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "com.tinytools.HotkeyManager")

public:
    explicit HotkeyManager(QObject* parent = nullptr);
    ~HotkeyManager();

    static HotkeyManager* instance();

    bool registerHotkey(HotkeyType::Type type, int key, Qt::KeyboardModifiers modifiers);
    bool unregisterHotkey(HotkeyType::Type type);
    // Re-registers only if key/modifiers actually changed. Returns false when
    // a change was attempted and registration failed.
    bool updateHotkey(HotkeyType::Type type, int key, Qt::KeyboardModifiers modifiers);
    void unregisterAll();

    // Query methods
    bool isHotkeyRegistered(HotkeyType::Type type) const;
    int getHotkeyKey(HotkeyType::Type type) const;
    Qt::KeyboardModifiers getHotkeyModifiers(HotkeyType::Type type) const;

    // Suspends all hotkeys, e.g. while a new combination is being recorded
    void setEnabled(bool enabled);
    bool isEnabled() const { return m_enabled; }

    // Windows virtual-key code for a Qt::Key, or 0 if the key cannot be used
    // as a global hotkey.
    static int toVirtualKey(int key);

public slots:
    Q_SCRIPTABLE void triggerHotkey(int type);

protected:
    bool nativeEventFilter(const QByteArray& eventType,
                          void* message,
                          qintptr* result) override;

signals:
    void hotkeyPressed(HotkeyType::Type type);

private slots:
    void onX11Event();

private:
    struct HotkeyData {
        int id;
        int key;
        Qt::KeyboardModifiers modifiers;
        bool registered;
    };

    QMap<HotkeyType::Type, HotkeyData> m_hotkeys;
    bool m_enabled;
    static int s_hotkeyIdCounter;
    static HotkeyManager* s_instance;

#ifdef __linux__
    bool m_useGnomeMediaKeys = false;
    void* m_x11Display = nullptr;
    class QSocketNotifier* m_x11Notifier = nullptr;
#endif

    bool registerPlatformHotkey(HotkeyType::Type type,
                                HotkeyData& hotkey,
                                int key,
                                Qt::KeyboardModifiers modifiers);
    bool unregisterHotkeyInternal(HotkeyType::Type type, const HotkeyData& hotkey);
    HotkeyData* getHotkeyData(HotkeyType::Type type);
    const HotkeyData* getHotkeyData(HotkeyType::Type type) const;

    Q_DISABLE_COPY(HotkeyManager)
};
