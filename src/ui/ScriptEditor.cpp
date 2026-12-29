#include "ScriptEditor.h"
#include "../models/AppConfig.h"
#include "Theme.h"
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QKeySequence>
#include <QLabel>
#include <QMessageBox>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QStackedWidget>
#include <QSyntaxHighlighter>
#include <QTabBar>
#include <QTextBlock>
#include <QVBoxLayout>

namespace {

// ponytail: regular expressions per line, not a JavaScript parser. Code inside
// ${...} of a template string is colored as part of the string.
class JavaScriptHighlighter : public QSyntaxHighlighter {
public:
    using QSyntaxHighlighter::QSyntaxHighlighter;

protected:
    enum State { Normal = 0, InComment = 1, InTemplate = 2 };

    void highlightBlock(const QString& text) override {
        static const QRegularExpression token(
            R"((?<comment>//.*$))"
            R"(|(?<block>/\*))"
            R"(|(?<template>`))"
            R"(|(?<string>"(?:\\.|[^"\\])*"?|'(?:\\.|[^'\\])*'?))"
            R"(|(?<regex>(?:(?<=[=(,:!&|?;])|(?<=[=(,:!&|?;] ))/(?:\\.|\[(?:\\.|[^\]\\])*\]|[^/\\\[*])+/[a-z]*))"
            R"(|(?<number>\b\d[\w.]*))"
            R"(|(?<keyword>\b(?:async|await|break|case|catch|class|const|continue|default|delete|do|else|export|)"
            R"(extends|false|finally|for|from|function|if|import|in|instanceof|let|new|null|of|return|static|super|)"
            R"(switch|this|throw|true|try|typeof|undefined|var|void|while|yield)\b))"
            R"(|(?<function>[A-Za-z_$][\w$]*(?=\s*\()))"
            R"(|[A-Za-z_$][\w$]*)");
        static const QRegularExpression commentEnd(R"(\*/)");
        static const QRegularExpression templateEnd(R"((?<!\\)(?:\\\\)*`)");

        const Theme::Colors& c = Theme::colors();
        int pos = 0;
        int state = qMax(0, previousBlockState());

        while (pos < text.length()) {
            if (state != Normal) {
                const QRegularExpressionMatch end =
                    (state == InComment ? commentEnd : templateEnd).match(text, pos);
                const int stop = end.hasMatch() ? int(end.capturedEnd()) : int(text.length());
                setFormat(pos, stop - pos, state == InComment ? c.codeComment : c.codeString);
                pos = stop;
                if (end.hasMatch())
                    state = Normal;
                continue;
            }

            const QRegularExpressionMatch match = token.match(text, pos);
            if (!match.hasMatch())
                break;
            const int start = int(match.capturedStart());
            const int length = int(match.capturedLength());
            pos = start + length;
            if (match.hasCaptured("comment")) {
                setFormat(start, length, c.codeComment);
            } else if (match.hasCaptured("block")) {
                setFormat(start, length, c.codeComment);
                state = InComment;
            } else if (match.hasCaptured("template")) {
                setFormat(start, length, c.codeString);
                state = InTemplate;
            } else if (match.hasCaptured("string") || match.hasCaptured("regex")) {
                setFormat(start, length, c.codeString);
            } else if (match.hasCaptured("number")) {
                setFormat(start, length, c.codeNumber);
            } else if (match.hasCaptured("keyword")) {
                setFormat(start, length, c.codeKeyword);
            } else if (match.hasCaptured("function")) {
                setFormat(start, length, c.codeFunction);
            }
        }
        setCurrentBlockState(state);
    }
};

class CodeEdit : public QPlainTextEdit {
public:
    explicit CodeEdit(const QString& text, QWidget* parent = nullptr) : QPlainTextEdit(parent) {
        QFont font = QFontDatabase::systemFont(QFontDatabase::FixedFont);
#ifdef Q_OS_WIN
        font.setFamilies({"Cascadia Mono", "Consolas"});
#endif
        font.setPointSizeF(11);
        setFont(font);
        setTabStopDistance(4 * fontMetrics().horizontalAdvance(' '));
        new JavaScriptHighlighter(document());
        setPlainText(text);

        m_gutter = new Gutter(this);
        connect(this, &QPlainTextEdit::blockCountChanged, this, &CodeEdit::layoutGutter);
        connect(this, &QPlainTextEdit::updateRequest, m_gutter, qOverload<>(&QWidget::update));
        connect(this, &QPlainTextEdit::cursorPositionChanged, m_gutter, qOverload<>(&QWidget::update));
        layoutGutter();
    }

protected:
    void resizeEvent(QResizeEvent* event) override {
        QPlainTextEdit::resizeEvent(event);
        layoutGutter();
    }

    void keyPressEvent(QKeyEvent* event) override {
        const bool newLine = event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter;
        if (!newLine || event->modifiers() != Qt::NoModifier) {
            QPlainTextEdit::keyPressEvent(event);
            return;
        }
        // Keep the indentation of the current line
        static const QRegularExpression leadingSpace("^\\s*");
        QTextCursor cursor = textCursor();
        const QString before = cursor.block().text().left(cursor.positionInBlock());
        cursor.insertText("\n" + leadingSpace.match(before).captured());
        setTextCursor(cursor);
        ensureCursorVisible();
    }

private:
    class Gutter : public QWidget {
    public:
        explicit Gutter(CodeEdit* editor) : QWidget(editor), m_editor(editor) {}

    protected:
        void paintEvent(QPaintEvent*) override { m_editor->paintGutter(this); }

    private:
        CodeEdit* m_editor;
    };

    void layoutGutter() {
        const int digits = qMax(2, int(QString::number(blockCount()).length()));
        const int width = fontMetrics().horizontalAdvance('0') * digits + 26;
        setViewportMargins(width, 8, 4, 8);
        const QRect area = contentsRect();
        m_gutter->setGeometry(area.left() + 1, viewport()->y(), width - 1, viewport()->height());
    }

    void paintGutter(QWidget* gutter) {
        const Theme::Colors& c = Theme::colors();
        QPainter painter(gutter);
        painter.setFont(font());
        for (QTextBlock block = firstVisibleBlock(); block.isValid(); block = block.next()) {
            const QRectF rect = blockBoundingGeometry(block).translated(contentOffset());
            if (rect.top() > gutter->height())
                break;
            painter.setPen(block == textCursor().block() ? c.text : c.muted);
            painter.drawText(QRectF(0, rect.top(), gutter->width() - 14, fontMetrics().height()),
                             Qt::AlignRight | Qt::AlignVCenter, QString::number(block.blockNumber() + 1));
        }
    }

    Gutter* m_gutter = nullptr;
};

} // namespace

QString ScriptEditor::title(Script script) {
    switch (script) {
    case InitScript:
        return tr("Page load");
    case OpenScript:
        return tr("Main hotkey");
    default:
        return tr("Alternative hotkey");
    }
}

QString ScriptEditor::description(Script script) {
    if (script == InitScript)
        return tr("Runs each time the page finishes loading.");

    const HotkeyType::Type type = script == OpenScript ? HotkeyType::MainToggle : HotkeyType::AlternativeToggle;
    const AppConfig* config = AppConfig::instance();
    // Qt calls the Win key "Meta"
    const QString hotkey = QKeySequence(config->getHotkeyKey(type) | config->getHotkeyModifiers(type))
                               .toString(QKeySequence::NativeText)
                               .replace("Meta", "Win");
    return tr("Runs when you open the window with %1.").arg(hotkey);
}

ScriptEditor::ScriptEditor(const WebResource& resource, Script current, QWidget* parent) : QDialog(parent) {
    setWindowTitle(tr("Scripts: %1").arg(resource.name));
    setWindowFlag(Qt::WindowMaximizeButtonHint);
    setMinimumSize(560, 400);
    resize(920, 660);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(20, 16, 20, 16);
    layout->setSpacing(12);

    auto* top = new QHBoxLayout();
    m_tabs = new QTabBar(this);
    m_tabs->setDrawBase(false);
    m_tabs->setExpanding(false);
    top->addWidget(m_tabs);
    top->addStretch();
    auto* wrap = new QPushButton(tr("Wrap lines"), this);
    wrap->setProperty("kind", "ghost");
    wrap->setAutoDefault(false);
    wrap->setCheckable(true);
    wrap->setChecked(true);
    top->addWidget(wrap);
    layout->addLayout(top);

    m_description = new QLabel(this);
    m_description->setProperty("role", "muted");
    m_description->setWordWrap(true);
    m_description->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(m_description);

    m_stack = new QStackedWidget(this);
    const QString texts[ScriptCount] = {resource.initScript, resource.openScript, resource.altOpenScript};
    for (int i = 0; i < ScriptCount; ++i) {
        m_editors[i] = new CodeEdit(texts[i], m_stack);
        m_editors[i]->setAccessibleName(title(Script(i)));
        m_editors[i]->setPlaceholderText(tr("No script. Type or paste JavaScript here."));
        connect(m_editors[i], &QPlainTextEdit::cursorPositionChanged, this, &ScriptEditor::updatePosition);
        m_stack->addWidget(m_editors[i]);
        m_tabs->addTab(title(Script(i)));
    }
    layout->addWidget(m_stack, 1);

    auto* bottom = new QHBoxLayout();
    m_position = new QLabel(this);
    m_position->setProperty("role", "muted");
    bottom->addWidget(m_position);
    bottom->addStretch();
    auto* cancelButton = new QPushButton(tr("Cancel"), this);
    cancelButton->setAutoDefault(false);
    auto* doneButton = new QPushButton(tr("Done"), this);
    doneButton->setProperty("kind", "primary");
    doneButton->setToolTip(tr("Keep the changes. They are saved together with the settings."));
    doneButton->setAutoDefault(false);
    bottom->addWidget(cancelButton);
    bottom->addWidget(doneButton);
    layout->addLayout(bottom);

    connect(wrap, &QPushButton::toggled, this, [this](bool on) {
        for (QPlainTextEdit* editor : m_editors)
            editor->setLineWrapMode(on ? QPlainTextEdit::WidgetWidth : QPlainTextEdit::NoWrap);
    });
    connect(m_tabs, &QTabBar::currentChanged, this, &ScriptEditor::showScript);
    connect(cancelButton, &QPushButton::clicked, this, &ScriptEditor::reject);
    connect(doneButton, &QPushButton::clicked, this, &QDialog::accept);

    m_tabs->setCurrentIndex(current);
    showScript(current);
}

QString ScriptEditor::text(Script script) const {
    return m_editors[script]->toPlainText();
}

void ScriptEditor::reject() {
    bool modified = false;
    for (const QPlainTextEdit* editor : m_editors)
        modified = modified || editor->document()->isModified();
    if (modified && QMessageBox::question(this, tr("Discard changes?"), tr("The script changes will be lost."),
                                          QMessageBox::Discard | QMessageBox::Cancel,
                                          QMessageBox::Cancel) != QMessageBox::Discard) {
        return;
    }
    QDialog::reject();
}

void ScriptEditor::showScript(int index) {
    QString text = description(Script(index));
    if (index != InitScript)
        text += " " + tr("The copied text is in window.tinyToolsClipboard.");
    m_description->setText(text);
    m_stack->setCurrentIndex(index);
    m_editors[index]->setFocus();
    updatePosition();
}

void ScriptEditor::updatePosition() {
    const auto* editor = qobject_cast<QPlainTextEdit*>(m_stack->currentWidget());
    if (!editor || !m_position)
        return;
    const QTextCursor cursor = editor->textCursor();
    m_position->setText(
        tr("Line %1, column %2").arg(cursor.blockNumber() + 1).arg(cursor.positionInBlock() + 1));
}
