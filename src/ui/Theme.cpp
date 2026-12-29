#include "Theme.h"
#include "../models/WebResource.h"
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFont>
#include <QHash>
#include <QIconEngine>
#include <QPainter>
#include <QPixmap>
#include <QStandardPaths>
#include <QStyleHints>
#include <QSvgRenderer>

namespace {

// 24x24 outlines, drawn with a 1.8 px round stroke.
const QHash<QString, QByteArray>& iconShapes() {
    static const QHash<QString, QByteArray> shapes = {
        {"settings", "<path d='M4 7h9M19 7h1M4 17h1M11 17h9'/><circle cx='16' cy='7' r='3'/>"
                     "<circle cx='8' cy='17' r='3'/>"},
        {"pin", "<path d='M12 16v5M8 3h8M9 3v6l-3 4v3h12v-3l-3-4V3'/>"},
        {"minimize", "<path d='M6 12h12'/>"},
        {"close", "<path d='M6.5 6.5l11 11M17.5 6.5l-11 11'/>"},
        {"plus", "<path d='M12 5v14M5 12h14'/>"},
        {"keyboard", "<rect x='3' y='6' width='18' height='12' rx='2.5'/>"
                     "<path d='M7 10h.01M11 10h.01M15 10h.01M8 14h8'/>"},
        {"import", "<path d='M12 4v11M7.5 10.5L12 15l4.5-4.5M4 20h16'/>"},
        {"export", "<path d='M12 15V4M7.5 8.5L12 4l4.5 4.5M4 20h16'/>"},
    };
    return shapes;
}

class LineIconEngine : public QIconEngine {
public:
    explicit LineIconEngine(const QByteArray& shape) : m_shape(shape) {}

    void paint(QPainter* painter, const QRect& rect, QIcon::Mode mode, QIcon::State state) override {
        const Theme::Colors& c = Theme::colors();
        const QColor color = mode == QIcon::Disabled ? c.border : state == QIcon::On ? c.accent : c.text;
        QSvgRenderer(QByteArray("<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' "
                                "stroke-width='1.8' stroke-linecap='round' stroke-linejoin='round' stroke='") +
                     color.name().toLatin1() + "'>" + m_shape + "</svg>")
            .render(painter, rect);
    }

    QPixmap pixmap(const QSize& size, QIcon::Mode mode, QIcon::State state) override {
        QPixmap result(size);
        result.fill(Qt::transparent);
        QPainter painter(&result);
        paint(&painter, QRect(QPoint(), size), mode, state);
        return result;
    }

    QIconEngine* clone() const override { return new LineIconEngine(m_shape); }

private:
    QByteArray m_shape;
};

QString siteIconPath(const QString& resourceId) {
    // Imported ids are regenerated, but settings.json can be edited by hand.
    const QString fileName = QString::fromLatin1(resourceId.toUtf8().toHex());
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/icons/" + fileName + ".png";
}

QPixmap letterIcon(const QString& name) {
    QPixmap pixmap(64, 64);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor::fromHsl(int(qHash(name, 0) % 360), 110, 105));
    painter.drawRoundedRect(pixmap.rect(), 16, 16);
    QFont font = QApplication::font();
    font.setPixelSize(38);
    font.setWeight(QFont::DemiBold);
    painter.setFont(font);
    painter.setPen(Qt::white);
    painter.drawText(pixmap.rect(), Qt::AlignCenter, name.trimmed().left(1).toUpper());
    return pixmap;
}

QString styleSheet() {
    QString qss = QStringLiteral(R"(
QDialog { background: @surface; }
QLabel { background: transparent; }
QLabel, QCheckBox { color: @text; }
QLabel[role="title"] { font-size: 20px; font-weight: 600; }
QLabel[role="section"] { font-size: 14px; font-weight: 600; }
QLabel[role="muted"] { color: @muted; font-size: 12px; }
QToolTip { background: @raised; color: @text; border: 1px solid @border; padding: 4px 6px; }

QFrame#sidebar { background: @frame; border: none; border-right: 1px solid @border; }
QFrame#footer { background: @surface; border: none; border-top: 1px solid @border; }
QFrame#card { background: @raised; border: 1px solid @border; border-radius: 10px; }
QFrame#divider { background: @border; border: none; }
QScrollArea, QWidget#page { background: transparent; border: none; }

QPushButton { background: @raised; color: @text; border: 1px solid @border; border-radius: 7px;
    padding: 6px 14px; min-height: 18px; }
QPushButton:hover { background: @hover; }
QPushButton:pressed { background: @border; }
QPushButton:focus { border-color: @accent; }
QPushButton:disabled { color: @muted; }
QPushButton[kind="primary"] { background: @accent; color: @onAccent; border-color: @accent; font-weight: 600; }
QPushButton[kind="primary"]:hover { background: @accentHover; }
QPushButton[kind="primary"]:focus { border-color: @text; }
QPushButton[kind="ghost"] { background: transparent; border-color: transparent; }
QPushButton[kind="ghost"]:hover { background: @hover; }
QPushButton[kind="ghost"]:checked { background: @raised; border-color: @border; }
QPushButton[kind="ghost"]:focus { border-color: @accent; }
QPushButton[kind="danger"] { color: @danger; }
QPushButton[kind="tool"] { background: transparent; border: 1px solid transparent; border-radius: 7px;
    padding: 0; min-height: 0; }
QPushButton[kind="tool"]:hover { background: @hover; }
QPushButton[kind="tool"]:focus { border-color: @accent; }
QPushButton#windowClose:hover { background: @dangerSoft; }

QLineEdit, QSpinBox, QComboBox { background: @surface; color: @text; border: 1px solid @border;
    border-radius: 7px; padding: 5px 9px; min-height: 20px;
    selection-background-color: @accent; selection-color: @onAccent; }
QLineEdit:hover, QSpinBox:hover, QComboBox:hover { border-color: @muted; }
QLineEdit:focus, QSpinBox:focus, QComboBox:focus { border-color: @accent; }
QComboBox::drop-down { border: none; width: 26px; }
QComboBox::down-arrow { image: url(:/icons/ui/chevron-down.svg); width: 12px; height: 12px; }
QComboBox QAbstractItemView { background: @raised; color: @text; border: 1px solid @border; padding: 4px;
    outline: none; selection-background-color: @hover; selection-color: @text; }
QSpinBox::up-button, QSpinBox::down-button { border: none; background: transparent; width: 22px; }
QSpinBox::up-arrow { image: url(:/icons/ui/chevron-up.svg); width: 10px; height: 10px; }
QSpinBox::down-arrow { image: url(:/icons/ui/chevron-down.svg); width: 10px; height: 10px; }

QSlider::groove:horizontal { background: @border; height: 4px; border-radius: 2px; }
QSlider::sub-page:horizontal { background: @accent; border-radius: 2px; }
QSlider::handle:horizontal { background: @accent; border: 3px solid @raised; width: 12px; height: 12px;
    margin: -7px 0; border-radius: 9px; }
QSlider::handle:horizontal:focus { border-color: @text; }

QListWidget { background: transparent; border: none; outline: none; }
QListWidget::item { color: @text; border: 1px solid transparent; border-radius: 7px; padding: 7px 8px; }
QListWidget::item:hover { background: @hover; }
QListWidget::item:selected { background: @raised; border-color: @border; color: @text; }
QListWidget::item:selected:focus { border-color: @accent; }

QTabBar { background: transparent; }
QTabBar::tab { background: transparent; color: @muted; border: 1px solid transparent; border-radius: 7px;
    padding: 5px 8px; margin-right: 2px; max-width: 180px; }
QTabBar::tab:hover { background: @hover; color: @text; }
QTabBar::tab:selected { background: @raised; border-color: @border; color: @text; }
QTabBar::tab:focus { border-color: @accent; }
QTabBar QToolButton { background: @frame; border: none; border-radius: 5px; color: @text; }

QPlainTextEdit { background: @raised; color: @text; border: 1px solid @border; border-radius: 10px;
    selection-background-color: @accent; selection-color: @onAccent; }
QPlainTextEdit:focus { border-color: @accent; }

QProgressBar { background: transparent; border: none; }
QProgressBar::chunk { background: @accent; }

QMenu { background: @raised; color: @text; border: 1px solid @border; padding: 5px; }
QMenu::item { padding: 6px 26px 6px 12px; border-radius: 5px; }
QMenu::item:selected { background: @hover; }
QMenu::item:disabled { color: @muted; }
QMenu::separator { background: @border; height: 1px; margin: 5px 8px; }

QScrollBar { background: transparent; border: none; margin: 0; }
QScrollBar:vertical { width: 10px; }
QScrollBar:horizontal { height: 10px; }
QScrollBar::handle { background: @scroll; border-radius: 3px; margin: 2px; }
QScrollBar::handle:vertical { min-height: 28px; }
QScrollBar::handle:horizontal { min-width: 28px; }
QScrollBar::handle:hover { background: @muted; }
QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; }
QScrollBar::add-page, QScrollBar::sub-page { background: transparent; }
)");
    const Theme::Colors& c = Theme::colors();
    // Longer names first: "@accentHover" must not be read as "@accent".
    const QList<QPair<QString, QString>> values = {
        {"@accentHover", c.accent.lighter(112).name()},
        {"@accent", c.accent.name()},
        {"@onAccent", c.onAccent.name()},
        {"@dangerSoft", QString("rgba(%1,%2,%3,90)").arg(c.danger.red()).arg(c.danger.green()).arg(c.danger.blue())},
        {"@danger", c.danger.name()},
        {"@surface", c.surface.name()},
        {"@frame", c.frame.name()},
        {"@raised", c.raised.name()},
        {"@hover", c.hover.name()},
        {"@border", c.border.name()},
        {"@scroll", c.border.name()},
        {"@muted", c.muted.name()},
        {"@text", c.text.name()},
    };
    for (const auto& [name, value] : values) {
        qss.replace(name, value);
    }
    return qss;
}

} // namespace

namespace Theme {

const Colors& colors() {
    static const Colors dark = {
        "#161918", "#1c201f", "#262b29", "#313735", "#3a413f", "#eceeed", "#9ca6a2", "#6fcf43", "#0f1f08",
        "#f2726c", "#82b7f2", "#e6b96b", "#d79ce3", "#84908c", "#92d874"};
    static const Colors light = {
        "#e7ece9", "#f6f8f7", "#ffffff", "#dbe2de", "#cfd7d3", "#18201d", "#5b6762", "#2c8010", "#ffffff",
        "#c23430", "#1d5cac", "#935600", "#873d9c", "#66726d", "#2b7311"};
    return QGuiApplication::styleHints()->colorScheme() == Qt::ColorScheme::Dark ? dark : light;
}

void install() {
    QFont font = QApplication::font();
    font.setPointSizeF(10);
    QApplication::setFont(font);
    QApplication::setWindowIcon(QIcon(":/icons/icon.png"));

    const auto apply = []() { qApp->setStyleSheet(styleSheet()); };
    apply();
    // Queued: the signal comes before the palette is updated.
    QObject::connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged, qApp, apply,
                     Qt::QueuedConnection);
}

QIcon icon(const QString& name) {
    const QByteArray shape = iconShapes().value(name);
    return shape.isEmpty() ? QIcon() : QIcon(new LineIconEngine(shape));
}

QIcon siteIcon(const WebResource& resource) {
    const QPixmap saved(siteIconPath(resource.id));
    const QPixmap pixmap = saved.isNull() ? letterIcon(resource.name) : saved;
    QIcon result(pixmap);
    // Otherwise the style tints the icon of a selected list item
    result.addPixmap(pixmap, QIcon::Selected);
    return result;
}

bool saveSiteIcon(const QString& resourceId, const QIcon& icon) {
    const QPixmap pixmap = icon.pixmap(QSize(64, 64), 1.0);
    const QString path = siteIconPath(resourceId);
    return !pixmap.isNull() && QDir().mkpath(QFileInfo(path).absolutePath()) && pixmap.save(path, "PNG");
}

void removeSiteIcon(const QString& resourceId) {
    QFile::remove(siteIconPath(resourceId));
}

} // namespace Theme
