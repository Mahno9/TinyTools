#pragma once
#include "../models/WebResource.h"
#include <QDialog>
#include <QList>

class HotkeyEdit;
class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QSlider;
class QSpinBox;
class QStackedWidget;

/**
 * @brief Settings window: a sidebar with pages and sites, and one page at a time
 *
 * Site edits (including add, delete, reorder and import) are transactional:
 * they are held in a working copy and reach ResourceManager only on Save/Apply.
 */
class SettingsDialog : public QDialog {
    Q_OBJECT

public:
    explicit SettingsDialog(QWidget* parent = nullptr);

signals:
    void testOpacity(int value);

private slots:
    void onAccepted();
    void onResetClicked();
    void onAddSiteClicked();
    void onDeleteSiteClicked();
    void onImportClicked();
    void onExportClicked();
    void onSitesReordered();

private:
    enum Page { GeneralPage, HotkeysPage, SitePage };

    QWidget* createSidebar();
    QWidget* createFooter();
    QWidget* createGeneralPage();
    QWidget* createHotkeysPage();
    QWidget* createSitePage();

    void loadSettings();
    bool saveSettings(); // false if validation failed (dialog stays open)
    bool validateSettings(QString* error);

    void showPage(Page page);
    void showSite(int index);
    void refreshSiteList(int selectedIndex = -1);
    void refreshStartupCombo();
    void updateSiteItem(int index);
    void updateScriptRows();
    void editScript(int script);
    WebResource* currentSite();

    // Working copy of the sites; applied to ResourceManager on save
    QList<WebResource> m_sites;
    int m_siteIndex = -1;
    bool m_loadingSite = false; // The fields are being filled, not edited

    QListWidget* m_pageList = nullptr;
    QListWidget* m_siteList = nullptr;
    QStackedWidget* m_pages = nullptr;
    QPushButton* m_resetButton = nullptr;

    // General page
    QComboBox* m_startupCombo = nullptr;
    QComboBox* m_themeCombo = nullptr;
    QSlider* m_opacitySlider = nullptr;
    QCheckBox* m_alwaysOnTopSwitch = nullptr;
    QCheckBox* m_showOnStartupSwitch = nullptr;
    QCheckBox* m_autoStartSwitch = nullptr;
    QCheckBox* m_minimizeToTraySwitch = nullptr;

    // Hotkeys page
    HotkeyEdit* m_mainHotkeyEdit = nullptr;
    HotkeyEdit* m_altHotkeyEdit = nullptr;

    // Site page
    QLabel* m_siteIcon = nullptr;
    QLabel* m_siteTitle = nullptr;
    QLineEdit* m_siteName = nullptr;
    QLineEdit* m_siteUrl = nullptr;
    QSpinBox* m_siteZoom = nullptr;
    QCheckBox* m_siteEnabled = nullptr;
    QList<QLabel*> m_scriptPreviews;

    Q_DISABLE_COPY(SettingsDialog)
};
