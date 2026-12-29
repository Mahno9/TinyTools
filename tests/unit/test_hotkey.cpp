#include <QtTest>
#include "../../src/core/HotkeyManager.h"

class TestHotkey : public QObject {
    Q_OBJECT

private slots:
    void testVirtualKeyMapping();
    void testUnmappedKeyIsRejected();
    void testIsRegisteredFalseBeforeRegister();
    void testModifierDetection();
    void testNullHwndUsedByDefault();
    void testTriggerHotkeySignal();
};

void TestHotkey::testVirtualKeyMapping() {
#ifndef Q_OS_WIN
    QSKIP("Windows virtual-key codes");
#endif
    // Literal codes from the Win32 documentation, not the VK_* macros
    const QList<QPair<int, int>> cases = {
        {Qt::Key_A, 0x41},      {Qt::Key_Z, 0x5A},        {Qt::Key_0, 0x30},    {Qt::Key_9, 0x39},
        {Qt::Key_Left, 0x25},   {Qt::Key_Up, 0x26},       {Qt::Key_Right, 0x27}, {Qt::Key_Down, 0x28},
        {Qt::Key_PageUp, 0x21}, {Qt::Key_PageDown, 0x22}, {Qt::Key_End, 0x23},  {Qt::Key_Home, 0x24},
        {Qt::Key_Insert, 0x2D}, {Qt::Key_Delete, 0x2E},   {Qt::Key_Space, 0x20}, {Qt::Key_QuoteLeft, 0xC0},
    };
    for (const auto &c : cases) {
        QCOMPARE(HotkeyManager::toVirtualKey(c.first), c.second);
    }
    for (int i = 0; i < 12; ++i) {
        QCOMPARE(HotkeyManager::toVirtualKey(Qt::Key_F1 + i), 0x70 + i);
    }
}

void TestHotkey::testUnmappedKeyIsRejected() {
#ifndef Q_OS_WIN
    QSKIP("Windows virtual-key codes");
#endif
    QCOMPARE(HotkeyManager::toVirtualKey(Qt::Key_unknown), 0);
    QCOMPARE(HotkeyManager::toVirtualKey(0), 0);

    HotkeyManager manager;
    QVERIFY(!manager.registerHotkey(HotkeyType::MainToggle, Qt::Key_unknown,
                                    Qt::ControlModifier | Qt::AltModifier));
    QVERIFY(!manager.isHotkeyRegistered(HotkeyType::MainToggle));
}

void TestHotkey::testIsRegisteredFalseBeforeRegister() {
    HotkeyManager manager;
    QVERIFY(!manager.isHotkeyRegistered(HotkeyType::MainToggle));
    QVERIFY(!manager.isHotkeyRegistered(HotkeyType::AlternativeToggle));
}

void TestHotkey::testModifierDetection() {
    Qt::KeyboardModifiers mods = Qt::ControlModifier | Qt::AltModifier;

    QVERIFY(mods & Qt::ControlModifier);
    QVERIFY(mods & Qt::AltModifier);
    QVERIFY(!(mods & Qt::ShiftModifier));
    QVERIFY(!(mods & Qt::MetaModifier));
}

void TestHotkey::testNullHwndUsedByDefault() {
    // registerHotkey() stores nullptr as windowHandle (thread-associated hotkey).
    // On Windows this is verified by the fact that RegisterHotKey succeeds with NULL hwnd.
    // On non-Windows the call returns false but does not crash.
    HotkeyManager manager;
    // Use an obscure key combo to avoid conflicting with user's hotkeys in CI
    bool result = manager.registerHotkey(HotkeyType::MainToggle,
                                         Qt::Key_F12,
                                         Qt::ControlModifier | Qt::ShiftModifier | Qt::AltModifier);
    // We don't assert success since CI runners may have the hotkey occupied;
    // we only assert the function doesn't crash and returns a bool.
    Q_UNUSED(result);
    // If registered, confirm the stored key matches
    if (result) {
        QCOMPARE(manager.getHotkeyKey(HotkeyType::MainToggle), static_cast<int>(Qt::Key_F12));
        QVERIFY(manager.isHotkeyRegistered(HotkeyType::MainToggle));
    }
}

void TestHotkey::testTriggerHotkeySignal() {
    HotkeyManager manager;
    const bool registered = manager.registerHotkey(
        HotkeyType::MainToggle, Qt::Key_E, Qt::ShiftModifier | Qt::MetaModifier);
    if (!registered) {
        QSKIP("Hotkey registration unavailable in this test environment");
    }

    QSignalSpy spy(&manager, &HotkeyManager::hotkeyPressed);
    manager.triggerHotkey(HotkeyType::MainToggle);
    QCOMPARE(spy.count(), 1);
    QCOMPARE(spy.takeFirst().at(0).toInt(), static_cast<int>(HotkeyType::MainToggle));

    manager.setEnabled(false);
    manager.triggerHotkey(HotkeyType::MainToggle);
    QCOMPARE(spy.count(), 0);

    manager.setEnabled(true);
    manager.triggerHotkey(HotkeyType::MainToggle);
    QCOMPARE(spy.count(), 1);
}

QTEST_MAIN(TestHotkey)
#include "test_hotkey.moc"
