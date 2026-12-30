#pragma once

#include "ui/AppContext.hpp"
#include <adwaita.h>
#include <map>
#include <memory>
#include <string>

namespace bedrock {

class PlayView;
class VersionsView;
class ModsView;
class NewsView;
class LogView;
class SettingsView;

class MainWindow {
public:
    MainWindow(AdwApplication* app, AppContext& ctx);
    ~MainWindow();

    void present();
    void navigateTo(const std::string& pageName);
    void showToast(const std::string& message);
    void refreshAll();
    GtkWindow* window() const { return GTK_WINDOW(m_window); }

private:
    GtkWidget* buildIconRail();
    GtkWidget* makeRailButton(const std::string& pageId,
                              const char* iconName,
                              const char* tooltip);
    void updateRailActiveState(const std::string& activePage);
    void applyThemeClass();
    void refreshAccountAvatar();
    void triggerImportApkDialog();
    void showAboutDialog();
    void openFolderPath(const std::string& path);

    AppContext& m_ctx;
    AdwApplicationWindow* m_window = nullptr;
    AdwNavigationSplitView* m_splitView = nullptr;
    AdwToastOverlay* m_toastOverlay = nullptr;
    GtkStack* m_stack = nullptr;

    std::map<std::string, GtkWidget*> m_railButtons;
    GtkWidget* m_quitBtn = nullptr;
    AdwAvatar* m_accountAvatar = nullptr;

    std::unique_ptr<PlayView> m_playView;
    std::unique_ptr<VersionsView> m_versionsView;
    std::unique_ptr<ModsView> m_modsView;
    std::unique_ptr<NewsView> m_newsView;
    std::unique_ptr<LogView> m_logView;
    std::unique_ptr<SettingsView> m_settingsView;
};

} // namespace bedrock
