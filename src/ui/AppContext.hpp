#pragma once

#include "core/ConfigStore.hpp"
#include "core/GameLauncher.hpp"
#include "core/GooglePlayService.hpp"
#include "core/HeroArtworkService.hpp"
#include "core/ModManager.hpp"
#include "core/NewsService.hpp"
#include "core/PathManager.hpp"
#include "core/ProfileManager.hpp"
#include "core/VersionManager.hpp"
#include <functional>
#include <gtk/gtk.h>
#include <string>

namespace bedrock {

struct AppContext {
    PathManager paths;
    ConfigStore config;
    ProfileManager profiles;
    VersionManager versions;
    ModManager mods;
    NewsService news;
    HeroArtworkService heroArtwork;
    GooglePlayService googlePlay;
    GameLauncher launcher;

    // UI coordination hooks wired by MainWindow
    std::function<void(const std::string& pageName)> navigateTo;
    std::function<void(const std::string& message)> showToast;
    std::function<void(const Profile* profileToEdit, bool isNew)> openProfileEditor;
    std::function<void()> openGoogleSignIn;
    std::function<void()> triggerImportApk;
    std::function<void()> refreshAll;
    std::function<void()> showAboutDialog;
    std::function<void(const std::string& path)> openFolder;

    AppContext()
        : paths(),
          config(paths),
          profiles(paths),
          versions(paths),
          mods(paths),
          news(),
          heroArtwork(paths),
          googlePlay(paths, versions),
          launcher(paths) {
        paths.ensureDirectories();
        profiles.pruneMissingMods(mods);
    }
};

} // namespace bedrock
