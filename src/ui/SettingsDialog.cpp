#include "SettingsDialog.h"
#include "../app/Constants.h"
#include "../core/HotkeyManager.h"
#include "../models/AppConfig.h"
#include "../models/ResourceManager.h"
#include "HotkeyEdit.h"
#include "ScriptEditor.h"
#include "Theme.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QScrollArea>
#include <QSet>
#include <QSignalBlocker>
#include <QSlider>
#include <QSpinBox>
#include <QStackedWidget>
#include <QVBoxLayout>

namespace {

bool hasRequiredModifier(Qt::KeyboardModifiers mods) {
    // Shift alone is not enough: a global "Shift+T" would swallow typing.
    return mods & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier);
}

// A check box drawn as an on/off switch.
class Switch : public QCheckBox {
public:
    using QCheckBox::QCheckBox;

    QSize sizeHint() const override { return {40, 24}; }
    QSize minimumSizeHint() const override { return sizeHint(); }

protected:
    bool hitButton(const QPoint& pos) const override { return rect().contains(pos); }

    void paintEvent(QPaintEvent*) override {
        const Theme::Colors& c = Theme::colors();
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const QRectF track = QRectF(0, (height() - 22) / 2.0, 40, 22).adjusted(1, 1, -1, -1);
        const QColor edge = hasFocus() ? c.text : isChecked() ? c.accent : c.muted;
        painter.setPen(QPen(edge, hasFocus() ? 1.6 : 1.2));
        painter.setBrush(isChecked() ? c.accent : c.surface);
        painter.drawRoundedRect(track, track.height() / 2, track.height() / 2);
        painter.setPen(Qt::NoPen);
        painter.setBrush(isChecked() ? c.onAccent : c.muted);
        const qreal x = isChecked() ? track.right() - 10 : track.left() + 10;
        painter.drawEllipse(QPointF(x, track.center().y()), 6, 6);
    }
};

QLabel* createLabel(const QString& text, const char* role) {
    auto* label = new QLabel(text);
    label->setProperty("role", role);
    label->setTextFormat(Qt::PlainText);
    return label;
}

QPushButton* createToolButton(const QString& iconName, const QString& toolTip) {
    auto* button = new QPushButton();
    button->setProperty("kind", "tool");
    button->setIcon(Theme::icon(iconName));
    button->setIconSize({18, 18});
    button->setFixedSize(30, 30);
    button->setToolTip(toolTip);
    button->setAccessibleName(toolTip);
    button->setAutoDefault(false);
    return button;
}

// A bordered group of rows: title and description on the left, control on the
// right.
class Card : public QFrame {
public:
    Card() {
        setObjectName("card");
        m_layout = new QVBoxLayout(this);
        m_layout->setContentsMargins(0, 0, 0, 0);
        m_layout->setSpacing(0);
    }

    // Returns the description label, which some rows update later.
    QLabel* addRow(const QString& title, const QString& description, QWidget* control, int controlStretch = 0) {
        if (m_layout->count() > 0) {
            auto* divider = new QFrame();
            divider->setObjectName("divider");
            divider->setFixedHeight(1);
            m_layout->addWidget(divider);
        }

        auto* row = new QHBoxLayout();
        row->setContentsMargins(16, 11, 16, 11);
        row->setSpacing(20);
        auto* texts = new QVBoxLayout();
        texts->setSpacing(2);
        texts->addWidget(new QLabel(title));
        QLabel* descriptionLabel = nullptr;
        if (!description.isNull()) {
            descriptionLabel = createLabel(description, "muted");
            descriptionLabel->setWordWrap(true);
            texts->addWidget(descriptionLabel);
        }
        row->addLayout(texts, 1);
        row->addWidget(control, controlStretch, Qt::AlignVCenter);
        m_layout->addLayout(row);
        control->setAccessibleName(title);
        return descriptionLabel;
    }

private:
    QVBoxLayout* m_layout;
};

// A page scrolls if the window is too small for it.
QScrollArea* createScrollPage(QVBoxLayout** layout) {
    auto* page = new QWidget();
    page->setObjectName("page");
    *layout = new QVBoxLayout(page);
    (*layout)->setContentsMargins(28, 24, 28, 24);
    (*layout)->setSpacing(10);

    auto* scroll = new QScrollArea();
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setWidget(page);
    scroll->viewport()->setAutoFillBackground(false);
    page->setAutoFillBackground(false);
    return scroll;
}

} // namespace

SettingsDialog::SettingsDialog(QWidget* parent) : QDialog(parent) {
    setWindowTitle(tr("TinyTools Settings"));
    setMinimumSize(700, 480);
    resize(880, 640);

    m_pages = new QStackedWidget(this);
    m_pages->addWidget(createGeneralPage());
    m_pages->addWidget(createHotkeysPage());
    m_pages->addWidget(createSitePage());

    auto* right = new QVBoxLayout();
    right->setSpacing(0);
    right->addWidget(m_pages, 1);
    right->addWidget(createFooter());

    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(createSidebar());
    layout->addLayout(right, 1);

    loadSettings();
    showPage(GeneralPage);
}

QWidget* SettingsDialog::createSidebar() {
    auto* sidebar = new QFrame(this);
    sidebar->setObjectName("sidebar");
    sidebar->setFixedWidth(230);
    auto* layout = new QVBoxLayout(sidebar);
    layout->setContentsMargins(12, 16, 12, 12);
    layout->setSpacing(6);

    m_pageList = new QListWidget(sidebar);
    m_pageList->setAccessibleName(tr("Settings pages"));
    m_pageList->setIconSize({18, 18});
    m_pageList->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_pageList->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    new QListWidgetItem(Theme::icon("settings"), tr("General"), m_pageList);
    new QListWidgetItem(Theme::icon("keyboard"), tr("Hotkeys"), m_pageList);
    m_pageList->setFixedHeight(76);
    layout->addWidget(m_pageList);

    auto* header = new QHBoxLayout();
    header->setContentsMargins(8, 10, 0, 0);
    header->setSpacing(0);
    header->addWidget(createLabel(tr("Sites"), "section"));
    header->addStretch();
    QPushButton* importButton = createToolButton("import", tr("Import sites from a file"));
    QPushButton* exportButton = createToolButton("export", tr("Export all sites to a file"));
    QPushButton* addButton = createToolButton("plus", tr("Add a site"));
    header->addWidget(importButton);
    header->addWidget(exportButton);
    header->addWidget(addButton);
    layout->addLayout(header);

    m_siteList = new QListWidget(sidebar);
    m_siteList->setAccessibleName(tr("Sites"));
    m_siteList->setToolTip(tr("Drag to change the order of the tabs"));
    m_siteList->setIconSize({18, 18});
    m_siteList->setDragDropMode(QAbstractItemView::InternalMove);
    m_siteList->setDefaultDropAction(Qt::MoveAction);
    m_siteList->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    layout->addWidget(m_siteList, 1);

    connect(m_pageList, &QListWidget::currentRowChanged, this, [this](int row) {
        if (row >= 0)
            showPage(Page(row));
    });
    connect(m_siteList, &QListWidget::currentRowChanged, this, [this](int row) {
        if (row >= 0)
            showSite(row);
    });
    connect(m_siteList->model(), &QAbstractItemModel::rowsMoved, this, &SettingsDialog::onSitesReordered);
    connect(addButton, &QPushButton::clicked, this, &SettingsDialog::onAddSiteClicked);
    connect(importButton, &QPushButton::clicked, this, &SettingsDialog::onImportClicked);
    connect(exportButton, &QPushButton::clicked, this, &SettingsDialog::onExportClicked);
    return sidebar;
}

QWidget* SettingsDialog::createFooter() {
    auto* footer = new QFrame(this);
    footer->setObjectName("footer");
    auto* layout = new QHBoxLayout(footer);
    layout->setContentsMargins(28, 12, 28, 12);
    layout->setSpacing(8);

    m_resetButton = new QPushButton(tr("Reset to defaults"), footer);
    m_resetButton->setProperty("kind", "ghost");
    m_resetButton->setToolTip(tr("Resets General and Hotkeys. Sites stay as they are."));
    auto* cancelButton = new QPushButton(tr("Cancel"), footer);
    auto* applyButton = new QPushButton(tr("Apply"), footer);
    auto* saveButton = new QPushButton(tr("Save"), footer);
    saveButton->setProperty("kind", "primary");
    for (QPushButton* button : {m_resetButton, cancelButton, applyButton})
        button->setAutoDefault(false);
    saveButton->setDefault(true);

    layout->addWidget(m_resetButton);
    layout->addStretch();
    layout->addWidget(cancelButton);
    layout->addWidget(applyButton);
    layout->addWidget(saveButton);

    connect(m_resetButton, &QPushButton::clicked, this, &SettingsDialog::onResetClicked);
    connect(cancelButton, &QPushButton::clicked, this, &QDialog::reject);
    connect(applyButton, &QPushButton::clicked, this, &SettingsDialog::saveSettings);
    connect(saveButton, &QPushButton::clicked, this, &SettingsDialog::onAccepted);
    return footer;
}

QWidget* SettingsDialog::createGeneralPage() {
    QVBoxLayout* layout = nullptr;
    QScrollArea* page = createScrollPage(&layout);
    layout->addWidget(createLabel(tr("General"), "title"));
    layout->addSpacing(4);

    auto* window = new Card();
    m_themeCombo = new QComboBox();
    m_themeCombo->addItem(tr("Same as system"), int(Qt::ColorScheme::Unknown));
    m_themeCombo->addItem(tr("Light"), int(Qt::ColorScheme::Light));
    m_themeCombo->addItem(tr("Dark"), int(Qt::ColorScheme::Dark));
    m_themeCombo->setMinimumWidth(190);
    window->addRow(tr("Theme"), tr("Changing it reloads the open pages."), m_themeCombo);

    auto* opacity = new QWidget();
    opacity->setFixedWidth(230);
    auto* opacityLayout = new QHBoxLayout(opacity);
    opacityLayout->setContentsMargins(0, 0, 0, 0);
    opacityLayout->setSpacing(12);
    m_opacitySlider = new QSlider(Qt::Horizontal);
    m_opacitySlider->setRange(20, 100);
    m_opacitySlider->setMinimumHeight(24);
    m_opacitySlider->setAccessibleName(tr("Window opacity"));
    auto* opacityValue = new QLabel();
    opacityValue->setMinimumWidth(40);
    opacityValue->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    opacityLayout->addWidget(m_opacitySlider, 1);
    opacityLayout->addWidget(opacityValue);
    connect(m_opacitySlider, &QSlider::valueChanged, this, [this, opacityValue](int value) {
        opacityValue->setText(QString("%1%").arg(value));
        emit testOpacity(value);
    });
    window->addRow(tr("Window opacity"), tr("The main window shows the change right away."), opacity);

    m_alwaysOnTopSwitch = new Switch();
    window->addRow(tr("Always on top"), tr("Keep the window above other windows."), m_alwaysOnTopSwitch);
    m_minimizeToTraySwitch = new Switch();
    window->addRow(tr("Close to tray"), tr("The close button hides the window and the app keeps running."),
                   m_minimizeToTraySwitch);
    layout->addWidget(window);

    layout->addSpacing(12);
    layout->addWidget(createLabel(tr("Startup"), "section"));
    auto* startup = new Card();
    m_startupCombo = new QComboBox();
    m_startupCombo->setMinimumWidth(190);
    m_startupCombo->setMaximumWidth(230);
    startup->addRow(tr("Site to open"), tr("Shown when the window opens."), m_startupCombo);
    m_autoStartSwitch = new Switch();
    startup->addRow(tr("Start with the system"), tr("Start TinyTools when you sign in."), m_autoStartSwitch);
    m_showOnStartupSwitch = new Switch();
    startup->addRow(tr("Show window at start"), tr("When off, the app starts in the tray."), m_showOnStartupSwitch);
    layout->addWidget(startup);
    layout->addStretch();
    return page;
}

QWidget* SettingsDialog::createHotkeysPage() {
    QVBoxLayout* layout = nullptr;
    QScrollArea* page = createScrollPage(&layout);
    layout->addWidget(createLabel(tr("Hotkeys"), "title"));
    QLabel* hint = createLabel(tr("They work in any app. Use Ctrl, Alt or Win together with another key."), "muted");
    hint->setWordWrap(true);
    layout->addWidget(hint);
    layout->addSpacing(4);

    auto* card = new Card();
    m_mainHotkeyEdit = new HotkeyEdit();
    m_mainHotkeyEdit->setFixedWidth(290);
    card->addRow(tr("Main hotkey"), tr("Opens the window and runs the site's main script."), m_mainHotkeyEdit);
    m_altHotkeyEdit = new HotkeyEdit();
    m_altHotkeyEdit->setFixedWidth(290);
    card->addRow(tr("Alternative hotkey"), tr("Opens the window and runs the site's alternative script."),
                 m_altHotkeyEdit);
    layout->addWidget(card);
    layout->addStretch();
    return page;
}

QWidget* SettingsDialog::createSitePage() {
    QVBoxLayout* layout = nullptr;
    QScrollArea* page = createScrollPage(&layout);

    auto* header = new QHBoxLayout();
    header->setSpacing(12);
    m_siteIcon = new QLabel();
    m_siteIcon->setFixedSize(28, 28);
    header->addWidget(m_siteIcon);
    m_siteTitle = createLabel(QString(), "title");
    // A long name must not widen the page
    m_siteTitle->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    header->addWidget(m_siteTitle, 1);
    auto* deleteButton = new QPushButton(tr("Delete site"));
    deleteButton->setProperty("kind", "danger");
    deleteButton->setAutoDefault(false);
    header->addWidget(deleteButton);
    layout->addLayout(header);
    layout->addSpacing(4);

    auto* card = new Card();
    m_siteName = new QLineEdit();
    card->addRow(tr("Name"), QString(), m_siteName, 3);
    m_siteUrl = new QLineEdit();
    m_siteUrl->setPlaceholderText("https://example.com");
    card->addRow(tr("Address"), QString(), m_siteUrl, 3);
    m_siteZoom = new QSpinBox();
    m_siteZoom->setRange(30, 300);
    m_siteZoom->setSingleStep(10);
    m_siteZoom->setSuffix("%");
    m_siteZoom->setFixedWidth(110);
    card->addRow(tr("Zoom"), tr("Ctrl + mouse wheel on the page changes it too."), m_siteZoom);
    m_siteEnabled = new Switch();
    card->addRow(tr("Show as a tab"), tr("When off, the site is kept only in the settings."), m_siteEnabled);
    layout->addWidget(card);

    layout->addSpacing(12);
    layout->addWidget(createLabel(tr("Scripts"), "section"));
    auto* scripts = new Card();
    for (int i = 0; i < ScriptEditor::ScriptCount; ++i) {
        const QString title = ScriptEditor::title(ScriptEditor::Script(i));
        auto* editButton = new QPushButton(tr("Edit"));
        editButton->setAutoDefault(false);
        m_scriptPreviews << scripts->addRow(title, "", editButton);
        editButton->setAccessibleName(tr("Edit script: %1").arg(title));
        connect(editButton, &QPushButton::clicked, this, [this, i]() { editScript(i); });
    }
    layout->addWidget(scripts);
    layout->addStretch();

    connect(m_siteName, &QLineEdit::textEdited, this, [this](const QString& text) {
        if (WebResource* site = currentSite()) {
            site->name = text.trimmed();
            updateSiteItem(m_siteIndex);
            refreshStartupCombo();
        }
    });
    connect(m_siteUrl, &QLineEdit::textEdited, this, [this](const QString& text) {
        if (WebResource* site = currentSite())
            site->url = text.trimmed();
    });
    connect(m_siteZoom, &QSpinBox::valueChanged, this, [this](int value) {
        if (WebResource* site = currentSite(); site && !m_loadingSite)
            site->zoomFactor = value / 100.0;
    });
    connect(m_siteEnabled, &QCheckBox::toggled, this, [this](bool on) {
        if (WebResource* site = currentSite(); site && !m_loadingSite) {
            site->isEnabled = on;
            updateSiteItem(m_siteIndex);
        }
    });
    connect(deleteButton, &QPushButton::clicked, this, &SettingsDialog::onDeleteSiteClicked);
    return page;
}

WebResource* SettingsDialog::currentSite() {
    return m_siteIndex >= 0 && m_siteIndex < m_sites.size() ? &m_sites[m_siteIndex] : nullptr;
}

void SettingsDialog::showPage(Page page) {
    m_pages->setCurrentIndex(page);
    m_resetButton->setVisible(page != SitePage);
    // One selection across both lists
    if (page == SitePage) {
        const QSignalBlocker blocker(m_pageList);
        m_pageList->setCurrentRow(-1);
    } else {
        const QSignalBlocker pageBlocker(m_pageList);
        const QSignalBlocker siteBlocker(m_siteList);
        m_pageList->setCurrentRow(page);
        m_siteList->setCurrentRow(-1);
        m_siteIndex = -1;
    }
}

void SettingsDialog::showSite(int index) {
    if (index < 0 || index >= m_sites.size())
        return;
    {
        const QSignalBlocker blocker(m_siteList);
        m_siteList->setCurrentRow(index);
    }
    m_siteIndex = index;
    const WebResource& site = m_sites[index];

    m_loadingSite = true;
    m_siteName->setText(site.name);
    m_siteUrl->setText(site.url);
    m_siteUrl->setCursorPosition(0);
    m_siteZoom->setValue(qRound(site.zoomFactor * 100));
    m_siteEnabled->setChecked(site.isEnabled);
    m_loadingSite = false;

    updateSiteItem(index);
    updateScriptRows();
    showPage(SitePage);
}

void SettingsDialog::updateSiteItem(int index) {
    const WebResource& site = m_sites[index];
    const QString name = site.name.isEmpty() ? tr("Unnamed site") : site.name;
    const QIcon icon = Theme::siteIcon(site);
    if (QListWidgetItem* item = m_siteList->item(index)) {
        item->setText(site.isEnabled ? name : tr("%1 (off)").arg(name));
        item->setIcon(icon);
    }
    if (index == m_siteIndex) {
        m_siteTitle->setText(name);
        m_siteIcon->setPixmap(icon.pixmap(QSize(28, 28), devicePixelRatioF()));
    }
}

void SettingsDialog::updateScriptRows() {
    const WebResource* site = currentSite();
    if (!site)
        return;
    const QString scripts[] = {site->initScript, site->openScript, site->altOpenScript};
    for (int i = 0; i < ScriptEditor::ScriptCount; ++i) {
        const QString script = scripts[i].trimmed();
        const QString size = script.isEmpty() ? tr("No script.") : tr("Lines: %1.").arg(script.count('\n') + 1);
        m_scriptPreviews[i]->setText(ScriptEditor::description(ScriptEditor::Script(i)) + " " + size);
    }
}

void SettingsDialog::editScript(int script) {
    WebResource* site = currentSite();
    if (!site)
        return;
    ScriptEditor editor(*site, ScriptEditor::Script(script), this);
    if (editor.exec() != QDialog::Accepted)
        return;
    site->initScript = editor.text(ScriptEditor::InitScript);
    site->openScript = editor.text(ScriptEditor::OpenScript);
    site->altOpenScript = editor.text(ScriptEditor::AltOpenScript);
    updateScriptRows();
}

void SettingsDialog::refreshSiteList(int selectedIndex) {
    {
        const QSignalBlocker blocker(m_siteList);
        m_siteList->clear();
        for (int i = 0; i < m_sites.size(); ++i) {
            auto* item = new QListWidgetItem(m_siteList);
            item->setData(Qt::UserRole, m_sites[i].id);
            // Drop only between items, not onto them
            item->setFlags(item->flags() & ~Qt::ItemIsDropEnabled);
            updateSiteItem(i);
        }
    }
    refreshStartupCombo();
    if (selectedIndex >= 0 && selectedIndex < m_sites.size())
        showSite(selectedIndex);
}

void SettingsDialog::refreshStartupCombo() {
    const QString selected = m_startupCombo->currentData().toString();
    m_startupCombo->clear();
    m_startupCombo->addItem(tr("Last used"), QString());
    for (const WebResource& site : std::as_const(m_sites))
        m_startupCombo->addItem(Theme::siteIcon(site), site.name, site.id);
    m_startupCombo->setCurrentIndex(qMax(0, m_startupCombo->findData(selected)));
}

void SettingsDialog::onSitesReordered() {
    QList<WebResource> reordered;
    for (int row = 0; row < m_siteList->count(); ++row) {
        const QString id = m_siteList->item(row)->data(Qt::UserRole).toString();
        for (const WebResource& site : std::as_const(m_sites)) {
            if (site.id == id)
                reordered << site;
        }
    }
    m_sites = reordered;
    refreshStartupCombo();
    showSite(m_siteList->currentRow());
}

void SettingsDialog::onDeleteSiteClicked() {
    const WebResource* site = currentSite();
    if (!site)
        return;
    if (QMessageBox::question(this, tr("Delete site"),
                              tr("Delete \"%1\" and its scripts? This takes effect when you press Save or Apply.")
                                  .arg(site->name),
                              QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) {
        return;
    }
    const int index = m_siteIndex;
    m_siteIndex = -1;
    m_sites.removeAt(index);
    refreshSiteList(qMin(index, int(m_sites.size()) - 1));
    if (m_sites.isEmpty())
        showPage(GeneralPage);
}

void SettingsDialog::onAddSiteClicked() {
    if (m_sites.size() >= Constants::MAX_RESOURCES) {
        QMessageBox::information(this, tr("Limit reached"),
                                 tr("TinyTools supports up to %1 sites.").arg(Constants::MAX_RESOURCES));
        return;
    }
    m_sites.append(WebResource::create(tr("New site"), QString()));
    refreshSiteList(int(m_sites.size()) - 1);
    m_siteName->setFocus();
    m_siteName->selectAll();
}

void SettingsDialog::onImportClicked() {
    const QString filePath =
        QFileDialog::getOpenFileName(this, tr("Import sites"), QString(), tr("JSON Files (*.json)"));
    if (filePath.isEmpty())
        return;

    // Imported sites contain JavaScript that runs inside the pages the user
    // opens - i.e. with access to their logged-in sessions. Make that explicit.
    if (QMessageBox::warning(this, tr("Import sites"),
                             tr("Imported sites can contain JavaScript that will run on the websites you open, with "
                                "access to your logged-in sessions on those sites.\n\nOnly import files from "
                                "sources you trust.\n\nContinue?"),
                             QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) {
        return;
    }

    QString error;
    const QList<WebResource> parsed = ResourceManager::parsePresets(filePath, &error);
    if (error.isEmpty() && parsed.isEmpty())
        error = tr("The file contains no valid sites.");
    if (!error.isEmpty()) {
        QMessageBox::warning(this, tr("Import failed"), error);
        return;
    }

    const int firstImported = int(m_sites.size());
    const int imported = qMin(int(parsed.size()), Constants::MAX_RESOURCES - firstImported);
    if (imported > 0) {
        m_sites.append(parsed.first(imported));
        refreshSiteList(firstImported);
    }
    if (imported < parsed.size()) {
        QMessageBox::information(this, tr("Import sites"),
                                 tr("Imported %1 of %2 sites: TinyTools supports up to %3.")
                                     .arg(qMax(0, imported))
                                     .arg(parsed.size())
                                     .arg(Constants::MAX_RESOURCES));
    }
}

void SettingsDialog::onExportClicked() {
    const QString filePath = QFileDialog::getSaveFileName(this, tr("Export sites"), "tinytools_presets.json",
                                                          tr("JSON Files (*.json)"));
    if (!filePath.isEmpty() && !ResourceManager::writePresets(filePath, m_sites))
        QMessageBox::warning(this, tr("Export failed"), tr("The file could not be written."));
}

void SettingsDialog::loadSettings() {
    // Read the current in-memory state. Deliberately no disk reload here:
    // it would clobber unsaved in-memory changes (e.g. debounced zoom updates).
    AppConfig* config = AppConfig::instance();

    m_mainHotkeyEdit->setHotkey(config->getHotkeyKey(HotkeyType::MainToggle),
                                config->getHotkeyModifiers(HotkeyType::MainToggle));
    m_altHotkeyEdit->setHotkey(config->getHotkeyKey(HotkeyType::AlternativeToggle),
                               config->getHotkeyModifiers(HotkeyType::AlternativeToggle));

    m_alwaysOnTopSwitch->setChecked(config->getAlwaysOnTop());
    m_opacitySlider->setValue(config->getWindowOpacity());
    m_showOnStartupSwitch->setChecked(config->getShowWindowOnStartup());
    m_autoStartSwitch->setChecked(config->getAutoStartOnLogin());
    m_minimizeToTraySwitch->setChecked(config->getMinimizeToTray());
    m_themeCombo->setCurrentIndex(m_themeCombo->findData(int(config->getTheme())));

    ResourceManager* rm = ResourceManager::instance();
    m_sites = rm->getAllResources();
    refreshSiteList();
    if (rm->getStartupMode() == ResourceManager::SelectedResource)
        m_startupCombo->setCurrentIndex(qMax(0, m_startupCombo->findData(rm->getDefaultResourceId())));
}

bool SettingsDialog::validateSettings(QString* error) {
    const int mainKey = m_mainHotkeyEdit->key();
    const Qt::KeyboardModifiers mainMod = m_mainHotkeyEdit->modifiers();
    const int altKey = m_altHotkeyEdit->key();
    const Qt::KeyboardModifiers altMod = m_altHotkeyEdit->modifiers();

    if (mainKey == 0) {
        *error = tr("The main hotkey is not set.");
    } else if (altKey == 0) {
        *error = tr("The alternative hotkey is not set.");
    } else if (!hasRequiredModifier(mainMod) || !hasRequiredModifier(altMod)) {
        *error = tr("A hotkey must include Ctrl, Alt or Win. Otherwise it would block normal typing in every app.");
    } else if (!HotkeyManager::toVirtualKey(mainKey) || !HotkeyManager::toVirtualKey(altKey)) {
        *error = tr("This key cannot be used in a hotkey. Choose a letter, digit, function or navigation key.");
    } else if (mainKey == altKey && mainMod == altMod) {
        *error = tr("The main and alternative hotkeys must be different.");
    }
    if (!error->isEmpty()) {
        showPage(HotkeysPage);
        return false;
    }

    for (int i = 0; i < m_sites.size(); ++i) {
        const WebResource& site = m_sites[i];
        if (site.name.isEmpty()) {
            *error = tr("Enter a name for this site.");
        } else if (!site.isValid()) {
            *error = tr("The address of \"%1\" is not valid. It must start with http:// or https://.").arg(site.name);
        }
        if (!error->isEmpty()) {
            showSite(i);
            return false;
        }
    }
    return true;
}

bool SettingsDialog::saveSettings() {
    m_mainHotkeyEdit->stopRecording();
    m_altHotkeyEdit->stopRecording();

    QString error;
    if (!validateSettings(&error)) {
        QMessageBox::warning(this, tr("Cannot save"), error);
        return false;
    }

    AppConfig* config = AppConfig::instance();
    config->setHotkey(HotkeyType::MainToggle, m_mainHotkeyEdit->key(), m_mainHotkeyEdit->modifiers());
    config->setHotkey(HotkeyType::AlternativeToggle, m_altHotkeyEdit->key(), m_altHotkeyEdit->modifiers());
    config->setAlwaysOnTop(m_alwaysOnTopSwitch->isChecked());
    config->setWindowOpacity(m_opacitySlider->value());
    config->setShowWindowOnStartup(m_showOnStartupSwitch->isChecked());
    config->setAutoStartOnLogin(m_autoStartSwitch->isChecked());
    config->setMinimizeToTray(m_minimizeToTraySwitch->isChecked());
    config->setTheme(Qt::ColorScheme(m_themeCombo->currentData().toInt()));

    // Apply the working copy to ResourceManager as a diff
    ResourceManager* rm = ResourceManager::instance();
    QSet<QString> siteIds;
    for (const WebResource& site : std::as_const(m_sites))
        siteIds.insert(site.id);
    const QList<WebResource> current = rm->getAllResources();
    for (const WebResource& resource : current) {
        if (!siteIds.contains(resource.id))
            rm->removeResource(resource.id);
    }

    QStringList orderedIds;
    for (int i = 0; i < m_sites.size(); ++i) {
        m_sites[i].order = i;
        if (rm->getResourceById(m_sites[i].id).isValid()) {
            rm->updateResource(m_sites[i]);
        } else {
            rm->addResource(m_sites[i]);
        }
        orderedIds << m_sites[i].id;
    }
    rm->reorderResources(orderedIds);

    const QString startupId = m_startupCombo->currentData().toString();
    if (startupId.isEmpty()) {
        rm->setStartupMode(ResourceManager::LastUsed);
    } else {
        rm->setStartupMode(ResourceManager::SelectedResource);
        rm->setDefaultResourceId(startupId);
    }

    if (!rm->saveToConfig()) {
        QMessageBox::warning(this, tr("Cannot save"),
                             tr("The settings could not be written to disk. The log has the details."));
        return false;
    }
    updateScriptRows(); // They mention the hotkeys
    return true;
}

void SettingsDialog::onAccepted() {
    if (saveSettings())
        accept();
}

void SettingsDialog::onResetClicked() {
    // Resets the controls only; nothing is applied until Save/Apply.
    m_mainHotkeyEdit->setHotkey(Qt::Key_T, Qt::ControlModifier | Qt::AltModifier);
    m_altHotkeyEdit->setHotkey(Qt::Key_S, Qt::ControlModifier | Qt::AltModifier);

    m_alwaysOnTopSwitch->setChecked(true);
    m_opacitySlider->setValue(90);
    m_showOnStartupSwitch->setChecked(true);
    m_autoStartSwitch->setChecked(false);
    m_minimizeToTraySwitch->setChecked(true);
    m_themeCombo->setCurrentIndex(0);
    m_startupCombo->setCurrentIndex(0);
}
