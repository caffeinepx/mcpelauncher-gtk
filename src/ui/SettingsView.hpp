#pragma once

#include "ui/AppContext.hpp"
#include <adwaita.h>
#include <gtk/gtk.h>

namespace bedrock {

class SettingsView {
public:
    explicit SettingsView(AppContext& ctx);
    GtkWidget* widget() const { return m_root; }

    void refresh();

private:
    GtkWidget* buildGeneralPage();
    GtkWidget* buildVersionsPage();
    GtkWidget* buildStoragePage();
    GtkWidget* buildDeveloperPage();
    GtkWidget* buildAboutPage();

    AppContext& m_ctx;
    GtkWidget* m_root = nullptr;
    GtkWidget* m_innerStack = nullptr;

    // General
    AdwActionRow* m_accountRow = nullptr;
    AdwAvatar* m_accountAvatar = nullptr;
    GtkWidget* m_checkinRefreshBtn = nullptr;
    GtkWidget* m_accountBtn = nullptr;
    bool m_emailRevealed = false;
    AdwComboRow* m_themeRow = nullptr;
    AdwComboRow* m_iconPackRow = nullptr;
    AdwComboRow* m_heroBgRow = nullptr;
    AdwActionRow* m_customBgRow = nullptr;
    AdwSwitchRow* m_showLogoRow = nullptr;
    GtkWidget* m_logoSizeScale = nullptr;
    AdwComboRow* m_logoPosRow = nullptr;
    AdwSwitchRow* m_keepOpenRow = nullptr;
    AdwSwitchRow* m_showLogRow = nullptr;
    AdwSwitchRow* m_checkUpdatesRow = nullptr;
    AdwSwitchRow* m_showExitBtnRow = nullptr;
    AdwSwitchRow* m_chromeOSRow = nullptr;
    AdwSwitchRow* m_trialModeRow = nullptr;
    AdwSwitchRow* m_keepApksRow = nullptr;

    // Versions
    AdwSwitchRow* m_betaRow = nullptr;
    AdwSwitchRow* m_verifySigRow = nullptr;
    AdwComboRow* m_archRow = nullptr;

    // Storage
    AdwActionRow* m_importPackRow = nullptr;
    AdwEntryRow* m_uriRow = nullptr;
    AdwPreferencesGroup* m_profileDirsGroup = nullptr;
    AdwActionRow* m_dataRootRow = nullptr;
    AdwActionRow* m_worldsDirRow = nullptr;
    AdwActionRow* m_resPacksRow = nullptr;
    AdwActionRow* m_behPacksRow = nullptr;
    AdwActionRow* m_defaultGameDataRow = nullptr;
    AdwActionRow* m_versionsDirRow = nullptr;
    AdwActionRow* m_modsDirRow = nullptr;
    AdwActionRow* m_cacheSizeRow = nullptr;

    // Developer
    AdwSwitchRow* m_swRenderRow = nullptr;
    AdwEntryRow* m_clientPathRow = nullptr;
    AdwEntryRow* m_v8FlagsRow = nullptr;
    AdwSwitchRow* m_webrtcRow = nullptr;

    bool m_syncing = false;
};

} // namespace bedrock
