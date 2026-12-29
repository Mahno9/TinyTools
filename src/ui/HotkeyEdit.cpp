#include "HotkeyEdit.h"
#include "../core/HotkeyManager.h"
#include <QApplication>
#include <QDebug>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLineEdit>
#include <QPushButton>

namespace {
bool isPureModifierKey(int key) {
  switch (key) {
  case 0:
  case Qt::Key_unknown:
  case Qt::Key_Control:
  case Qt::Key_Shift:
  case Qt::Key_Alt:
  case Qt::Key_Meta:
  case Qt::Key_AltGr:
  case Qt::Key_Super_L:
  case Qt::Key_Super_R:
  case Qt::Key_Hyper_L:
  case Qt::Key_Hyper_R:
  case Qt::Key_Direction_L:
  case Qt::Key_Direction_R:
  case Qt::Key_Mode_switch:
    return true;
  default:
    return false;
  }
}

#ifdef __linux__
// Map X11/XKB hardware keycode (evdev + 8) for standard alphanumeric and
// punctuation keys so hotkeys record consistently across keyboard layouts
// (e.g. Russian/English) and Shift states.
int keyFromLinuxScanCode(quint32 scanCode) {
  switch (scanCode) {
  case 10: return Qt::Key_1;
  case 11: return Qt::Key_2;
  case 12: return Qt::Key_3;
  case 13: return Qt::Key_4;
  case 14: return Qt::Key_5;
  case 15: return Qt::Key_6;
  case 16: return Qt::Key_7;
  case 17: return Qt::Key_8;
  case 18: return Qt::Key_9;
  case 19: return Qt::Key_0;
  case 20: return Qt::Key_Minus;
  case 21: return Qt::Key_Equal;
  case 24: return Qt::Key_Q;
  case 25: return Qt::Key_W;
  case 26: return Qt::Key_E;
  case 27: return Qt::Key_R;
  case 28: return Qt::Key_T;
  case 29: return Qt::Key_Y;
  case 30: return Qt::Key_U;
  case 31: return Qt::Key_I;
  case 32: return Qt::Key_O;
  case 33: return Qt::Key_P;
  case 34: return Qt::Key_BracketLeft;
  case 35: return Qt::Key_BracketRight;
  case 38: return Qt::Key_A;
  case 39: return Qt::Key_S;
  case 40: return Qt::Key_D;
  case 41: return Qt::Key_F;
  case 42: return Qt::Key_G;
  case 43: return Qt::Key_H;
  case 44: return Qt::Key_J;
  case 45: return Qt::Key_K;
  case 46: return Qt::Key_L;
  case 47: return Qt::Key_Semicolon;
  case 48: return Qt::Key_Apostrophe;
  case 49: return Qt::Key_QuoteLeft;
  case 51: return Qt::Key_Backslash;
  case 52: return Qt::Key_Z;
  case 53: return Qt::Key_X;
  case 54: return Qt::Key_C;
  case 55: return Qt::Key_V;
  case 56: return Qt::Key_B;
  case 57: return Qt::Key_N;
  case 58: return Qt::Key_M;
  case 59: return Qt::Key_Comma;
  case 60: return Qt::Key_Period;
  case 61: return Qt::Key_Slash;
  default: return 0;
  }
}
#endif

int normalizeKeyEvent(const QKeyEvent *keyEvent) {
  int key = keyEvent->key();

#ifdef __linux__
  const int fromScan = keyFromLinuxScanCode(keyEvent->nativeScanCode());
  if (fromScan != 0) {
    return fromScan;
  }
#endif

  // Normalize shifted US symbols and Russian Cyrillic keys to physical keys
  switch (key) {
  case Qt::Key_Exclam:      return Qt::Key_1;
  case Qt::Key_At:          return Qt::Key_2;
  case Qt::Key_NumberSign:  return Qt::Key_3;
  case Qt::Key_Dollar:      return Qt::Key_4;
  case Qt::Key_Percent:     return Qt::Key_5;
  case Qt::Key_AsciiCircum: return Qt::Key_6;
  case Qt::Key_Ampersand:   return Qt::Key_7;
  case Qt::Key_Asterisk:    return Qt::Key_8;
  case Qt::Key_ParenLeft:   return Qt::Key_9;
  case Qt::Key_ParenRight:  return Qt::Key_0;
  case Qt::Key_AsciiTilde:  return Qt::Key_QuoteLeft;
  case Qt::Key_Underscore:  return Qt::Key_Minus;
  case Qt::Key_Plus:        return Qt::Key_Equal;
  case Qt::Key_BraceLeft:   return Qt::Key_BracketLeft;
  case Qt::Key_BraceRight:  return Qt::Key_BracketRight;
  case Qt::Key_Bar:         return Qt::Key_Backslash;
  case Qt::Key_Colon:       return Qt::Key_Semicolon;
  case Qt::Key_QuoteDbl:    return Qt::Key_Apostrophe;
  case Qt::Key_Less:        return Qt::Key_Comma;
  case Qt::Key_Greater:     return Qt::Key_Period;
  case Qt::Key_Question:    return Qt::Key_Slash;
  case Qt::Key_Backtab:     return Qt::Key_Tab;
  // Russian ЙЦУКЕН layout
  case 0x0419: case 0x0439: return Qt::Key_Q;
  case 0x0426: case 0x0446: return Qt::Key_W;
  case 0x0423: case 0x0443: return Qt::Key_E;
  case 0x041A: case 0x043A: return Qt::Key_R;
  case 0x0415: case 0x0435: return Qt::Key_T;
  case 0x041D: case 0x043D: return Qt::Key_Y;
  case 0x0413: case 0x0433: return Qt::Key_U;
  case 0x0428: case 0x0448: return Qt::Key_I;
  case 0x0429: case 0x0449: return Qt::Key_O;
  case 0x0417: case 0x0437: return Qt::Key_P;
  case 0x0425: case 0x0445: return Qt::Key_BracketLeft;
  case 0x042A: case 0x044A: return Qt::Key_BracketRight;
  case 0x0424: case 0x0444: return Qt::Key_A;
  case 0x042B: case 0x044B: return Qt::Key_S;
  case 0x0412: case 0x0432: return Qt::Key_D;
  case 0x0410: case 0x0430: return Qt::Key_F;
  case 0x041F: case 0x043F: return Qt::Key_G;
  case 0x0420: case 0x0440: return Qt::Key_H;
  case 0x041E: case 0x043E: return Qt::Key_J;
  case 0x041B: case 0x043B: return Qt::Key_K;
  case 0x0414: case 0x0434: return Qt::Key_L;
  case 0x0416: case 0x0436: return Qt::Key_Semicolon;
  case 0x042D: case 0x044D: return Qt::Key_Apostrophe;
  case 0x0401: case 0x0451: return Qt::Key_QuoteLeft;
  case 0x042F: case 0x044F: return Qt::Key_Z;
  case 0x0427: case 0x0447: return Qt::Key_X;
  case 0x0421: case 0x0441: return Qt::Key_C;
  case 0x041C: case 0x043C: return Qt::Key_V;
  case 0x0418: case 0x0438: return Qt::Key_B;
  case 0x0422: case 0x0442: return Qt::Key_N;
  case 0x042C: case 0x044C: return Qt::Key_M;
  case 0x0411: case 0x0431: return Qt::Key_Comma;
  case 0x042E: case 0x044E: return Qt::Key_Period;
  default:                  return key;
  }
}
} // namespace

HotkeyEdit::HotkeyEdit(QWidget *parent) : QWidget(parent) {
  QHBoxLayout *layout = new QHBoxLayout(this);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->setSpacing(8);

  m_lineEdit = new QLineEdit(this);
  m_lineEdit->setPlaceholderText("Ctrl+Alt+T");
  m_lineEdit->setToolTip("Enter hotkey (e.g., Ctrl+Alt+T) or click Record");

  m_recordButton = new QPushButton("Record", this);
  m_recordButton->setToolTip("Click and press the desired key combination");
  m_recordButton->setMinimumWidth(84);
  m_recordButton->setAutoDefault(false);

  layout->addWidget(m_lineEdit, 1);
  layout->addWidget(m_recordButton);

  connect(m_recordButton, &QPushButton::clicked, this,
          &HotkeyEdit::onRecordClicked);
  connect(m_lineEdit, &QLineEdit::textEdited, this, &HotkeyEdit::onTextEdited);

  // Install event filter on line edit to capture key presses during recording
  m_lineEdit->installEventFilter(this);
}

HotkeyEdit::~HotkeyEdit() {
  // The dialog can close mid-recording; global hotkeys must come back.
  stopRecording();
}

void HotkeyEdit::setHotkey(int key, Qt::KeyboardModifiers modifiers) {
  m_key = key;
  m_modifiers = modifiers;
  updateDisplay();
}

QString HotkeyEdit::hotkeyString() const {
  if (m_key == 0)
    return QString();

  QStringList parts;
  if (m_modifiers & Qt::ControlModifier)
    parts << "Ctrl";
  if (m_modifiers & Qt::AltModifier)
    parts << "Alt";
  if (m_modifiers & Qt::ShiftModifier)
    parts << "Shift";
  if (m_modifiers & Qt::MetaModifier)
    parts << "Win";

  parts << keyToString(m_key);
  return parts.join("+");
}

void HotkeyEdit::setHotkeyString(const QString &str) {
  parseHotkeyString(str);
  updateDisplay();
}

void HotkeyEdit::startRecording() {
  if (m_recording)
    return;

  // Suspend global hotkeys while recording so pressing a currently registered
  // combination reaches this widget instead of being intercepted by the OS.
  if (HotkeyManager *hm = HotkeyManager::instance()) {
    hm->setEnabled(false);
  }

  m_recording = true;
  m_recordButton->setText("Cancel");
  m_lineEdit->setText("Press hotkey...");
  m_lineEdit->setFocus();
  m_lineEdit->setReadOnly(true);

  // Grab keyboard to ensure we get all key events
  m_lineEdit->grabKeyboard();

  emit recordingStarted();
  qDebug() << "HotkeyEdit: Recording started";
}

void HotkeyEdit::stopRecording() {
  if (!m_recording)
    return;

  m_recording = false;
  m_recordButton->setText("Record");
  m_lineEdit->setReadOnly(false);
  m_lineEdit->releaseKeyboard();

  updateDisplay();

  if (HotkeyManager *hm = HotkeyManager::instance()) {
    hm->setEnabled(true);
  }

  emit recordingStopped();
  qDebug() << "HotkeyEdit: Recording stopped";
}

void HotkeyEdit::onRecordClicked() {
  if (m_recording) {
    stopRecording();
  } else {
    startRecording();
  }
}

void HotkeyEdit::onTextEdited(const QString &text) {
  // Parse manually entered hotkey
  if (!m_recording) {
    int oldKey = m_key;
    Qt::KeyboardModifiers oldMods = m_modifiers;

    parseHotkeyString(text);

    if (oldKey != m_key || oldMods != m_modifiers) {
      emit hotkeyChanged(m_key, m_modifiers);
    }
  }
}

bool HotkeyEdit::eventFilter(QObject *watched, QEvent *event) {
  if (watched == m_lineEdit && m_recording) {
    if (event->type() == QEvent::KeyPress) {
      QKeyEvent *keyEvent = static_cast<QKeyEvent *>(event);

      int rawKey = keyEvent->key();
      Qt::KeyboardModifiers mods = keyEvent->modifiers();

      // Ignore pure modifier and layout-switch keys
      if (isPureModifierKey(rawKey)) {
        return true;
      }

      int key = normalizeKeyEvent(keyEvent);

      // Escape cancels recording
      if (key == Qt::Key_Escape) {
        stopRecording();
        return true;
      }

      // Only keep standard modifier flags (Ctrl, Alt, Shift, Meta)
      mods &= (Qt::ControlModifier | Qt::AltModifier | Qt::ShiftModifier |
               Qt::MetaModifier);

      // Require Ctrl/Alt/Win: a bare (or Shift-only) global hotkey would
      // intercept normal typing in every application system-wide.
      if (!(mods & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier))) {
        m_lineEdit->setText("Add Ctrl, Alt or Win...");
        return true; // keep recording
      }

      // Save the new hotkey
      m_key = key;
      m_modifiers = mods;

      qDebug() << "HotkeyEdit: Recorded" << hotkeyString();

      stopRecording();
      emit hotkeyChanged(m_key, m_modifiers);

      return true;
    }

    // Block all other key events during recording
    if (event->type() == QEvent::KeyRelease) {
      return true;
    }
  }

  return QWidget::eventFilter(watched, event);
}

void HotkeyEdit::focusOutEvent(QFocusEvent *event) {
  if (m_recording) {
    stopRecording();
  }
  QWidget::focusOutEvent(event);
}

void HotkeyEdit::updateDisplay() {
  m_lineEdit->blockSignals(true);
  m_lineEdit->setText(hotkeyString());
  m_lineEdit->blockSignals(false);
}

void HotkeyEdit::parseHotkeyString(const QString &str) {
  m_key = 0;
  m_modifiers = Qt::NoModifier;

  if (str.isEmpty())
    return;

  QStringList parts = str.split('+', Qt::SkipEmptyParts);

  for (const QString &part : parts) {
    QString p = part.trimmed().toLower();

    if (p == "ctrl" || p == "control") {
      m_modifiers |= Qt::ControlModifier;
    } else if (p == "alt") {
      m_modifiers |= Qt::AltModifier;
    } else if (p == "shift") {
      m_modifiers |= Qt::ShiftModifier;
    } else if (p == "win" || p == "meta" || p == "super") {
      m_modifiers |= Qt::MetaModifier;
    } else {
      // It's the key
      m_key = stringToKey(part.trimmed());
    }
  }
}

QString HotkeyEdit::keyToString(int key) const {
  // Handle special keys
  switch (key) {
  case Qt::Key_Space:
    return "Space";
  case Qt::Key_Return:
  case Qt::Key_Enter:
    return "Enter";
  case Qt::Key_Tab:
  case Qt::Key_Backtab:
    return "Tab";
  case Qt::Key_Backspace:
    return "Backspace";
  case Qt::Key_Delete:
    return "Delete";
  case Qt::Key_Insert:
    return "Insert";
  case Qt::Key_Home:
    return "Home";
  case Qt::Key_End:
    return "End";
  case Qt::Key_PageUp:
    return "PageUp";
  case Qt::Key_PageDown:
    return "PageDown";
  case Qt::Key_Left:
    return "Left";
  case Qt::Key_Right:
    return "Right";
  case Qt::Key_Up:
    return "Up";
  case Qt::Key_Down:
    return "Down";
  case Qt::Key_Escape:
    return "Esc";
  case Qt::Key_QuoteLeft:
  case Qt::Key_AsciiTilde:
    return "`";
  case Qt::Key_Minus:
    return "-";
  case Qt::Key_Equal:
    return "=";
  case Qt::Key_BracketLeft:
    return "[";
  case Qt::Key_BracketRight:
    return "]";
  case Qt::Key_Backslash:
    return "\\";
  case Qt::Key_Semicolon:
    return ";";
  case Qt::Key_Apostrophe:
    return "'";
  case Qt::Key_Comma:
    return ",";
  case Qt::Key_Period:
    return ".";
  case Qt::Key_Slash:
    return "/";
  case Qt::Key_F1:
    return "F1";
  case Qt::Key_F2:
    return "F2";
  case Qt::Key_F3:
    return "F3";
  case Qt::Key_F4:
    return "F4";
  case Qt::Key_F5:
    return "F5";
  case Qt::Key_F6:
    return "F6";
  case Qt::Key_F7:
    return "F7";
  case Qt::Key_F8:
    return "F8";
  case Qt::Key_F9:
    return "F9";
  case Qt::Key_F10:
    return "F10";
  case Qt::Key_F11:
    return "F11";
  case Qt::Key_F12:
    return "F12";
  default:
    // For printable characters
    if (key >= Qt::Key_A && key <= Qt::Key_Z) {
      return QString(QChar(key));
    }
    if (key >= Qt::Key_0 && key <= Qt::Key_9) {
      return QString(QChar(key));
    }
    // Return key code for unknown keys
    return QString::number(key);
  }
}

int HotkeyEdit::stringToKey(const QString &str) const {
  QString s = str.toUpper();

  // Single character
  if (s.length() == 1) {
    QChar c = s[0];
    if (c.isLetter() && c.unicode() >= 'A' && c.unicode() <= 'Z') {
      return Qt::Key_A + (c.unicode() - 'A');
    }
    if (c.isDigit()) {
      return Qt::Key_0 + (c.unicode() - '0');
    }
    switch (c.unicode()) {
    case '`':
    case '~':
      return Qt::Key_QuoteLeft;
    case '-':
      return Qt::Key_Minus;
    case '=':
      return Qt::Key_Equal;
    case '[':
      return Qt::Key_BracketLeft;
    case ']':
      return Qt::Key_BracketRight;
    case '\\':
      return Qt::Key_Backslash;
    case ';':
      return Qt::Key_Semicolon;
    case '\'':
      return Qt::Key_Apostrophe;
    case ',':
      return Qt::Key_Comma;
    case '.':
      return Qt::Key_Period;
    case '/':
      return Qt::Key_Slash;
    default:
      break;
    }
  }

  // Check for numeric key code
  bool ok;
  int keyCode = str.toInt(&ok);
  if (ok && keyCode > 0) {
    return keyCode;
  }

  // Named keys
  if (s == "SPACE")
    return Qt::Key_Space;
  if (s == "ENTER" || s == "RETURN")
    return Qt::Key_Return;
  if (s == "TAB")
    return Qt::Key_Tab;
  if (s == "BACKSPACE")
    return Qt::Key_Backspace;
  if (s == "DELETE" || s == "DEL")
    return Qt::Key_Delete;
  if (s == "INSERT" || s == "INS")
    return Qt::Key_Insert;
  if (s == "HOME")
    return Qt::Key_Home;
  if (s == "END")
    return Qt::Key_End;
  if (s == "PAGEUP" || s == "PGUP")
    return Qt::Key_PageUp;
  if (s == "PAGEDOWN" || s == "PGDN")
    return Qt::Key_PageDown;
  if (s == "LEFT")
    return Qt::Key_Left;
  if (s == "RIGHT")
    return Qt::Key_Right;
  if (s == "UP")
    return Qt::Key_Up;
  if (s == "DOWN")
    return Qt::Key_Down;
  if (s == "ESC" || s == "ESCAPE")
    return Qt::Key_Escape;
  if (s == "GRAVE" || s == "TILDE")
    return Qt::Key_QuoteLeft;
  if (s == "F1")
    return Qt::Key_F1;
  if (s == "F2")
    return Qt::Key_F2;
  if (s == "F3")
    return Qt::Key_F3;
  if (s == "F4")
    return Qt::Key_F4;
  if (s == "F5")
    return Qt::Key_F5;
  if (s == "F6")
    return Qt::Key_F6;
  if (s == "F7")
    return Qt::Key_F7;
  if (s == "F8")
    return Qt::Key_F8;
  if (s == "F9")
    return Qt::Key_F9;
  if (s == "F10")
    return Qt::Key_F10;
  if (s == "F11")
    return Qt::Key_F11;
  if (s == "F12")
    return Qt::Key_F12;

  return 0;
}
