#include <QtTest>
#include <QLineEdit>
#include "../../src/core/HotkeyManager.h"
#include "../../src/ui/HotkeyEdit.h"

class TestHotkeyEdit : public QObject {
    Q_OBJECT

private slots:
    void testSetHotkeyFormatsString();
    void testParseSimpleCombo();
    void testParseNamedKeys();
    void testParseWinModifierAliases();
    void testParseIsCaseInsensitive();
    void testRoundTrip();
    void testEmptyAndInvalidInput();
    void testRecordSuperComboIgnoresSuperKeyPress();
    void testRecordRussianLayoutNormalizesToLatin();
    void testClosingWhileRecordingRestoresHotkeys();
};

void TestHotkeyEdit::testSetHotkeyFormatsString() {
    HotkeyEdit edit;
    edit.setHotkey(Qt::Key_T, Qt::ControlModifier | Qt::AltModifier);
    QCOMPARE(edit.hotkeyString(), QString("Ctrl+Alt+T"));

    edit.setHotkey(Qt::Key_F5, Qt::ShiftModifier);
    QCOMPARE(edit.hotkeyString(), QString("Shift+F5"));

    edit.setHotkey(Qt::Key_Space, Qt::MetaModifier);
    QCOMPARE(edit.hotkeyString(), QString("Win+Space"));
}

void TestHotkeyEdit::testParseSimpleCombo() {
    HotkeyEdit edit;
    edit.setHotkeyString("Ctrl+Alt+T");
    QCOMPARE(edit.key(), static_cast<int>(Qt::Key_T));
    QCOMPARE(edit.modifiers(), Qt::ControlModifier | Qt::AltModifier);
}

void TestHotkeyEdit::testParseNamedKeys() {
    HotkeyEdit edit;

    edit.setHotkeyString("Ctrl+Space");
    QCOMPARE(edit.key(), static_cast<int>(Qt::Key_Space));

    edit.setHotkeyString("Ctrl+PageDown");
    QCOMPARE(edit.key(), static_cast<int>(Qt::Key_PageDown));

    edit.setHotkeyString("Alt+F12");
    QCOMPARE(edit.key(), static_cast<int>(Qt::Key_F12));
    QCOMPARE(edit.modifiers(), Qt::AltModifier);

    edit.setHotkeyString("Ctrl+Del");
    QCOMPARE(edit.key(), static_cast<int>(Qt::Key_Delete));
}

void TestHotkeyEdit::testParseWinModifierAliases() {
    HotkeyEdit edit;
    for (const QString &alias : {QString("Win"), QString("Meta"), QString("Super")}) {
        edit.setHotkeyString(alias + "+Z");
        QCOMPARE(edit.modifiers(), Qt::MetaModifier);
        QCOMPARE(edit.key(), static_cast<int>(Qt::Key_Z));
    }
}

void TestHotkeyEdit::testParseIsCaseInsensitive() {
    HotkeyEdit edit;
    edit.setHotkeyString("cTrL+aLt+t");
    QCOMPARE(edit.key(), static_cast<int>(Qt::Key_T));
    QCOMPARE(edit.modifiers(), Qt::ControlModifier | Qt::AltModifier);
}

void TestHotkeyEdit::testRoundTrip() {
    HotkeyEdit source;
    HotkeyEdit target;

    const QList<QPair<int, Qt::KeyboardModifiers>> cases = {
        {Qt::Key_T, Qt::ControlModifier | Qt::AltModifier},
        {Qt::Key_F9, Qt::ControlModifier | Qt::ShiftModifier | Qt::MetaModifier},
        {Qt::Key_9, Qt::AltModifier},
        {Qt::Key_Home, Qt::ControlModifier},
    };

    for (const auto &c : cases) {
        source.setHotkey(c.first, c.second);
        target.setHotkeyString(source.hotkeyString());
        QCOMPARE(target.key(), c.first);
        QCOMPARE(target.modifiers(), c.second);
    }
}

void TestHotkeyEdit::testEmptyAndInvalidInput() {
    HotkeyEdit edit;

    edit.setHotkeyString("");
    QCOMPARE(edit.key(), 0);
    QCOMPARE(edit.modifiers(), Qt::NoModifier);
    QVERIFY(edit.hotkeyString().isEmpty());

    // Modifiers only, no key
    edit.setHotkeyString("Ctrl+");
    QCOMPARE(edit.key(), 0);
    QCOMPARE(edit.modifiers(), Qt::ControlModifier);

    // Unknown key name yields no key
    edit.setHotkeyString("Ctrl+NoSuchKey");
    QCOMPARE(edit.key(), 0);
}

void TestHotkeyEdit::testRecordSuperComboIgnoresSuperKeyPress() {
    HotkeyEdit edit;
    QLineEdit *lineEdit = edit.findChild<QLineEdit *>();
    QVERIFY(lineEdit != nullptr);

    edit.startRecording();
    QVERIFY(edit.isRecording());

    // Pressing Super_L while Ctrl is held must not prematurely finish recording
    QKeyEvent superPress(QEvent::KeyPress, Qt::Key_Super_L,
                         Qt::ControlModifier | Qt::MetaModifier);
    QCoreApplication::sendEvent(lineEdit, &superPress);
    QVERIFY(edit.isRecording());

    // Pressing E completes Ctrl+Win+E
    QKeyEvent ePress(QEvent::KeyPress, Qt::Key_E,
                     Qt::ControlModifier | Qt::MetaModifier);
    QCoreApplication::sendEvent(lineEdit, &ePress);
    QVERIFY(!edit.isRecording());
    QCOMPARE(edit.key(), static_cast<int>(Qt::Key_E));
    QCOMPARE(edit.modifiers(), Qt::ControlModifier | Qt::MetaModifier);
    QCOMPARE(edit.hotkeyString(), QString("Ctrl+Win+E"));
}

void TestHotkeyEdit::testRecordRussianLayoutNormalizesToLatin() {
    HotkeyEdit edit;
    QLineEdit *lineEdit = edit.findChild<QLineEdit *>();
    QVERIFY(lineEdit != nullptr);

    edit.startRecording();
    // 0x0423 is Cyrillic 'У', which sits on the physical 'E' key
    QKeyEvent cyrillicPress(QEvent::KeyPress, 0x0423,
                            Qt::ShiftModifier | Qt::MetaModifier);
    QCoreApplication::sendEvent(lineEdit, &cyrillicPress);
    QVERIFY(!edit.isRecording());
    QCOMPARE(edit.key(), static_cast<int>(Qt::Key_E));
    QCOMPARE(edit.modifiers(), Qt::ShiftModifier | Qt::MetaModifier);
    QCOMPARE(edit.hotkeyString(), QString("Shift+Win+E"));
}

void TestHotkeyEdit::testClosingWhileRecordingRestoresHotkeys() {
    HotkeyManager manager;
    {
        HotkeyEdit edit;
        edit.startRecording();
        QVERIFY(!manager.isEnabled());
    }
    QVERIFY(manager.isEnabled());
}

QTEST_MAIN(TestHotkeyEdit)
#include "test_hotkeyedit.moc"
