#pragma once
#include <QColor>
#include <QIcon>
#include <QString>

struct WebResource;

/**
 * @brief Colors, icons and the application style sheet
 *
 * Everything follows the current color scheme. Icons pick their color when
 * they are painted, so they need no refresh after a theme change.
 */
namespace Theme {

struct Colors {
    QColor frame;    // window chrome, sidebar
    QColor surface;  // dialog background
    QColor raised;   // cards, inputs, selected tab
    QColor hover;
    QColor border;
    QColor text;
    QColor muted;
    QColor accent;
    QColor onAccent;
    QColor danger;
    // Script editor
    QColor codeKeyword;
    QColor codeString;
    QColor codeNumber;
    QColor codeComment;
    QColor codeFunction;
};

const Colors& colors();

// Applies the style sheet now and after every color scheme change.
void install();

// Line icon by name, e.g. "settings"; an empty icon if the name is unknown.
QIcon icon(const QString& name);

// Site icon saved from the page, or a colored letter if there is none yet.
QIcon siteIcon(const WebResource& resource);
bool saveSiteIcon(const QString& resourceId, const QIcon& icon);
void removeSiteIcon(const QString& resourceId);

} // namespace Theme
