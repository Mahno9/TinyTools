#pragma once
#include <QObject>
#include <QClipboard>

class ClipboardManager : public QObject {
    Q_OBJECT
    
public:
    explicit ClipboardManager(QObject* parent = nullptr);
    
    QString getText() const;
    bool hasText() const;
    bool hasImage() const;
    void setText(const QString& text);
    
    static bool isValidText(const QString& text);
    
private:
    QClipboard* m_clipboard;
};
