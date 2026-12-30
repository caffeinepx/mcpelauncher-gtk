#pragma once

#include "core/PathManager.hpp"
#include <adwaita.h>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>

namespace bedrock {

inline GdkTexture* loadUserAvatarTexture(const PathManager& paths) {
    namespace fs = std::filesystem;
    std::vector<fs::path> candidates;
    candidates.push_back(paths.cacheDir() / "google_avatar.png");

    if (const char* user = std::getenv("USER"); user && *user) {
        candidates.push_back(fs::path("/var/lib/AccountsService/icons") / user);
    }
    if (const char* home = std::getenv("HOME"); home && *home) {
        candidates.push_back(fs::path(home) / ".face");
        candidates.push_back(fs::path(home) / ".face.icon");
    }

    std::error_code ec;
    for (const auto& p : candidates) {
        if (!fs::exists(p, ec) || !fs::is_regular_file(p, ec)) continue;
        GError* err = nullptr;
        GdkTexture* tex = gdk_texture_new_from_filename(p.c_str(), &err);
        if (tex) return tex;
        if (err) g_error_free(err);
    }
    return nullptr;
}

inline void applyUserAvatar(AdwAvatar* avatar, const PathManager& paths, const std::string& displayName) {
    if (!avatar) return;
    adw_avatar_set_text(avatar, displayName.empty() ? "Account" : displayName.c_str());
    adw_avatar_set_show_initials(avatar, TRUE);
    if (GdkTexture* tex = loadUserAvatarTexture(paths)) {
        adw_avatar_set_custom_image(avatar, GDK_PAINTABLE(tex));
        g_object_unref(tex);
    } else {
        adw_avatar_set_custom_image(avatar, nullptr);
    }
}

} // namespace bedrock
