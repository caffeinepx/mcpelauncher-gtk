#pragma once

#include "core/PathManager.hpp"
#include <string>

namespace bedrock {

struct AppConfig {
    std::string activeProfile = "Default";
    bool keepLauncherOpen = true;
    bool showGameLogOnLaunch = false;
    bool checkForUpdates = true;
    bool downloadBetaVersions = false;
    bool verifyApkSignatures = true;
    std::string preferredArch = "auto";
    bool softwareRendering = false;
    std::string customClientPath;
    std::string defaultV8Flags;
    bool webrtcDebug = false;
    std::string googleEmail;
    std::string googleUserId;
    std::string uiTheme = "gtk";              // "gtk" | "minecraft"
    std::string iconPack = "solar";           // "solar" | "plumpy" | "iconsax"
    bool showSidebarExitButton = false;
    std::string heroBackgroundMode = "default"; // "default" | "custom"
    std::string customHeroImagePath;
    bool showHeroLogo = true;
    int heroLogoSize = 62;                      // height in px (32..130)
    std::string heroLogoPosition = "top-center"; // "top-center" | "center" | "top-left" | "top-right" | "bottom-left"
    bool chromeOSMode = false;
    bool trialMode = false; // implies chromeOSMode
    bool keepApks = false;
};

class ConfigStore {
public:
    explicit ConfigStore(const PathManager& paths);

    const AppConfig& config() const { return m_config; }
    AppConfig& config() { return m_config; }

    bool load();
    bool save() const;
    void resetDefaults();

private:
    const PathManager& m_paths;
    AppConfig m_config;
};

} // namespace bedrock
