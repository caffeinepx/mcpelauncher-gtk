#pragma once

#include "ui/AppContext.hpp"
#include <adwaita.h>
#include <gtk/gtk.h>
#include <memory>
#include <string>

namespace bedrock {

class PlayView {
public:
    explicit PlayView(AppContext& ctx);
    ~PlayView();
    GtkWidget* widget() const { return m_root; }

    void refresh();
    void setProgressState(bool active, double fraction, const std::string& label);

private:
    void rebuildProfileMenu();
    void applyHeroBackground();
    void applyHeroLogo();
    void onLaunchClicked();
    std::string resolveActiveVersionDir(std::string& outDisplayVersion, std::string& outArch) const;

    AppContext& m_ctx;
    GtkWidget* m_root = nullptr;

    // Full-bleed hero widgets
    GtkWidget* m_heroOverlay = nullptr;
    GtkWidget* m_heroPic = nullptr;
    GtkWidget* m_heroScrim = nullptr;
    AdwClamp* m_brandLogoClamp = nullptr;
    GtkWidget* m_brandLogoPic = nullptr;
    int m_loadedLogoHeight = 0;
    std::string m_loadedHeroKey;

    // Seamless MC-style 3-column bottom dock
    GtkWidget* m_profileMenuBtn = nullptr;
    GtkWidget* m_profileNameLabel = nullptr;
    GtkWidget* m_profileVerLabel = nullptr;
    GtkWidget* m_profilePopoverBox = nullptr;
    GtkWidget* m_launchBtn = nullptr;
    GtkWidget* m_launchIcon = nullptr;
    GtkWidget* m_launchLabel = nullptr;
    GtkWidget* m_modsStatusLabel = nullptr;

    // Progress indicator (visible during APK import / Play download)
    GtkWidget* m_progressBox = nullptr;
    GtkWidget* m_progressBar = nullptr;
    GtkWidget* m_progressLabel = nullptr;

    std::shared_ptr<bool> m_alive = std::make_shared<bool>(true);
};

} // namespace bedrock
