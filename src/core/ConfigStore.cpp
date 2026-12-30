#include "core/ConfigStore.hpp"

#include <json-glib/json-glib.h>

namespace bedrock {

namespace {

std::string getStr(JsonObject* obj, const char* key, const std::string& fallback = "") {
    if (!json_object_has_member(obj, key)) return fallback;
    const char* v = json_object_get_string_member(obj, key);
    return v ? std::string(v) : fallback;
}

bool getBool(JsonObject* obj, const char* key, bool fallback) {
    if (!json_object_has_member(obj, key)) return fallback;
    return json_object_get_boolean_member(obj, key);
}

} // namespace

ConfigStore::ConfigStore(const PathManager& paths) : m_paths(paths) {
    load();
}

bool ConfigStore::load() {
    auto path = m_paths.settingsJsonPath();
    std::error_code ec;
    if (!std::filesystem::exists(path, ec)) {
        return false;
    }

    JsonParser* parser = json_parser_new();
    GError* error = nullptr;
    gboolean ok = json_parser_load_from_file(parser, path.c_str(), &error);
    if (!ok) {
        if (error) g_error_free(error);
        g_object_unref(parser);
        return false;
    }

    JsonNode* root = json_parser_get_root(parser);
    if (root && JSON_NODE_HOLDS_OBJECT(root)) {
        JsonObject* obj = json_node_get_object(root);
        m_config.activeProfile = getStr(obj, "activeProfile", "Default");
        m_config.keepLauncherOpen = getBool(obj, "keepLauncherOpen", true);
        m_config.showGameLogOnLaunch = getBool(obj, "showGameLogOnLaunch", false);
        m_config.checkForUpdates = getBool(obj, "checkForUpdates", true);
        m_config.downloadBetaVersions = getBool(obj, "downloadBetaVersions", false);
        m_config.verifyApkSignatures = getBool(obj, "verifyApkSignatures", true);
        m_config.preferredArch = getStr(obj, "preferredArch", "auto");
        m_config.softwareRendering = getBool(obj, "softwareRendering", false);
        m_config.customClientPath = getStr(obj, "customClientPath", "");
        m_config.defaultV8Flags = getStr(obj, "defaultV8Flags", "");
        m_config.webrtcDebug = getBool(obj, "webrtcDebug", false);
        m_config.googleEmail = getStr(obj, "googleEmail", "");
        m_config.googleUserId = getStr(obj, "googleUserId", "");
        m_config.uiTheme = getStr(obj, "uiTheme", "gtk");
        m_config.iconPack = getStr(obj, "iconPack", "solar");
        if (m_config.iconPack != "solar" && m_config.iconPack != "plumpy" &&
            m_config.iconPack != "iconsax") {
            m_config.iconPack = "solar";
        }
        m_config.showSidebarExitButton = getBool(obj, "showSidebarExitButton", false);
        m_config.heroBackgroundMode = getStr(obj, "heroBackgroundMode", "default");
        if (m_config.heroBackgroundMode != "custom") {
            m_config.heroBackgroundMode = "default";
        }
        m_config.customHeroImagePath = getStr(obj, "customHeroImagePath", "");
        m_config.showHeroLogo = getBool(obj, "showHeroLogo", true);
        if (json_object_has_member(obj, "heroLogoSize")) {
            m_config.heroLogoSize = static_cast<int>(json_object_get_int_member(obj, "heroLogoSize"));
        }
        m_config.heroLogoPosition = getStr(obj, "heroLogoPosition", "top-center");
        m_config.chromeOSMode = getBool(obj, "chromeOSMode", false);
        m_config.trialMode = getBool(obj, "trialMode", false);
        m_config.keepApks = getBool(obj, "keepApks", false);
    }

    g_object_unref(parser);
    return true;
}

bool ConfigStore::save() const {
    m_paths.ensureDirectories();
    JsonBuilder* b = json_builder_new();
    json_builder_begin_object(b);

    json_builder_set_member_name(b, "activeProfile");
    json_builder_add_string_value(b, m_config.activeProfile.c_str());

    json_builder_set_member_name(b, "keepLauncherOpen");
    json_builder_add_boolean_value(b, m_config.keepLauncherOpen);

    json_builder_set_member_name(b, "showGameLogOnLaunch");
    json_builder_add_boolean_value(b, m_config.showGameLogOnLaunch);

    json_builder_set_member_name(b, "checkForUpdates");
    json_builder_add_boolean_value(b, m_config.checkForUpdates);

    json_builder_set_member_name(b, "downloadBetaVersions");
    json_builder_add_boolean_value(b, m_config.downloadBetaVersions);

    json_builder_set_member_name(b, "verifyApkSignatures");
    json_builder_add_boolean_value(b, m_config.verifyApkSignatures);

    json_builder_set_member_name(b, "preferredArch");
    json_builder_add_string_value(b, m_config.preferredArch.c_str());

    json_builder_set_member_name(b, "softwareRendering");
    json_builder_add_boolean_value(b, m_config.softwareRendering);

    json_builder_set_member_name(b, "customClientPath");
    json_builder_add_string_value(b, m_config.customClientPath.c_str());

    json_builder_set_member_name(b, "defaultV8Flags");
    json_builder_add_string_value(b, m_config.defaultV8Flags.c_str());

    json_builder_set_member_name(b, "webrtcDebug");
    json_builder_add_boolean_value(b, m_config.webrtcDebug);

    json_builder_set_member_name(b, "googleEmail");
    json_builder_add_string_value(b, m_config.googleEmail.c_str());

    json_builder_set_member_name(b, "googleUserId");
    json_builder_add_string_value(b, m_config.googleUserId.c_str());

    json_builder_set_member_name(b, "uiTheme");
    json_builder_add_string_value(b, m_config.uiTheme.c_str());

    json_builder_set_member_name(b, "iconPack");
    json_builder_add_string_value(b, m_config.iconPack.c_str());

    json_builder_set_member_name(b, "showSidebarExitButton");
    json_builder_add_boolean_value(b, m_config.showSidebarExitButton);

    json_builder_set_member_name(b, "heroBackgroundMode");
    json_builder_add_string_value(b, m_config.heroBackgroundMode.c_str());

    json_builder_set_member_name(b, "customHeroImagePath");
    json_builder_add_string_value(b, m_config.customHeroImagePath.c_str());

    json_builder_set_member_name(b, "showHeroLogo");
    json_builder_add_boolean_value(b, m_config.showHeroLogo);

    json_builder_set_member_name(b, "heroLogoSize");
    json_builder_add_int_value(b, m_config.heroLogoSize);

    json_builder_set_member_name(b, "heroLogoPosition");
    json_builder_add_string_value(b, m_config.heroLogoPosition.c_str());

    json_builder_set_member_name(b, "chromeOSMode");
    json_builder_add_boolean_value(b, m_config.chromeOSMode);

    json_builder_set_member_name(b, "trialMode");
    json_builder_add_boolean_value(b, m_config.trialMode);

    json_builder_set_member_name(b, "keepApks");
    json_builder_add_boolean_value(b, m_config.keepApks);

    json_builder_end_object(b);

    JsonGenerator* gen = json_generator_new();
    json_generator_set_pretty(gen, TRUE);
    JsonNode* root = json_builder_get_root(b);
    json_generator_set_root(gen, root);

    GError* error = nullptr;
    gboolean ok = json_generator_to_file(gen, m_paths.settingsJsonPath().c_str(), &error);
    if (error) g_error_free(error);

    json_node_free(root);
    g_object_unref(gen);
    g_object_unref(b);
    return ok == TRUE;
}

void ConfigStore::resetDefaults() {
    std::string email = m_config.googleEmail;
    std::string uid = m_config.googleUserId;
    m_config = AppConfig{};
    m_config.googleEmail = std::move(email);
    m_config.googleUserId = std::move(uid);
    save();
}

} // namespace bedrock
