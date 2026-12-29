#pragma once
#include "../models/WebResource.h"
#include <QDialog>

class QLabel;
class QPlainTextEdit;
class QStackedWidget;
class QTabBar;

/**
 * @brief Separate window for reading and editing the scripts of one site
 */
class ScriptEditor : public QDialog {
    Q_OBJECT

public:
    enum Script { InitScript, OpenScript, AltOpenScript, ScriptCount };

    static QString title(Script script);
    static QString description(Script script);

    ScriptEditor(const WebResource& resource, Script current, QWidget* parent = nullptr);

    QString text(Script script) const;

public slots:
    void reject() override;

private:
    void showScript(int index);
    void updatePosition();

    QTabBar* m_tabs = nullptr;
    QStackedWidget* m_stack = nullptr;
    QLabel* m_description = nullptr;
    QLabel* m_position = nullptr;
    QPlainTextEdit* m_editors[ScriptCount] = {};

    Q_DISABLE_COPY(ScriptEditor)
};
