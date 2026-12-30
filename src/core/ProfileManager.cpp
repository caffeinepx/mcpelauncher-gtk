#include "core/ProfileManager.hpp"

#include <algorithm>
#include <fstream>
#include <json-glib/json-glib.h>
#include <sstream>

namespace bedrock {

namespace {

std::string versionTypeToStr(VersionType t) {
    switch (t) {
        case VersionType::LatestGooglePlay: return "latest_google_play";
        case VersionType::LockedCode: return "locked_code";
        case VersionType::LockedDir: return "locked_dir";
    }
    return "latest_google_play";
}

VersionType versionTypeFromStr(const std::string& s) {
    if (s == "locked_code") return VersionType::LockedCode;
    if (s == "locked_dir") return VersionType::LockedDir;
    return VersionType::LatestGooglePlay;
}

std::string trim(const std::string& s) {
    auto b = s.find_first_not_of(" \t\r\n");
    if (b == std::string::npos) return "";
    auto e = s.find_last_not_of(" \t\r\n");
    return s.substr(b, e - b + 1);
}

std::string getStr(JsonObject* obj, const char* key, const std::string& fallback = "") {
    if (!json_object_has_member(obj, key)) return fallback;
    const char* v = json_object_get_string_member(obj, key);
    return v ? std::string(v) : fallback;
}

bool getBool(JsonObject* obj, const char* key, bool fallback = false) {
    if (!json_object_has_member(obj, key)) return fallback;
    return json_object_get_boolean_member(obj, key);
}

int getInt(JsonObject* obj, const char* key, int fallback = 0) {
    if (!json_object_has_member(obj, key)) return fallback;
    return static_cast<int>(json_object_get_int_member(obj, key));
}

} // namespace

ProfileManager::ProfileManager(const PathManager& paths) : m_paths(paths) {
    load();
}

void ProfileManager::ensureDefaultProfile() {
    auto* def = findByName("Default");
    if (!def) {
        Profile p;
        p.name = "Default";
        p.nameLocked = true;
        m_profiles.insert(m_profiles.begin(), std::move(p));
    } else {
        def->nameLocked = true;
    }
    if (!findByName(m_activeName)) {
        m_activeName = "Default";
    }
}

bool ProfileManager::isValidName(const std::string& name) {
    return !name.empty() && name.find('/') == std::string::npos && name.find('\\') == std::string::npos;
}

bool ProfileManager::load() {
    m_profiles.clear();
    m_activeName = "Default";

    auto jsonPath = m_paths.profilesJsonPath();
    std::error_code ec;
    if (std::filesystem::exists(jsonPath, ec)) {
        JsonParser* parser = json_parser_new();
        GError* err = nullptr;
        if (json_parser_load_from_file(parser, jsonPath.c_str(), &err)) {
            JsonNode* root = json_parser_get_root(parser);
            if (root && JSON_NODE_HOLDS_OBJECT(root)) {
                JsonObject* rootObj = json_node_get_object(root);
                m_activeName = getStr(rootObj, "selected", "Default");
                if (json_object_has_member(rootObj, "profiles")) {
                    JsonArray* arr = json_object_get_array_member(rootObj, "profiles");
                    guint len = json_array_get_length(arr);
                    for (guint i = 0; i < len; ++i) {
                        JsonObject* po = json_array_get_object_element(arr, i);
                        if (!po) continue;
                        Profile p;
                        p.name = getStr(po, "name", "Profile");
                        p.nameLocked = (p.name == "Default");
                        p.versionType = versionTypeFromStr(getStr(po, "versionType", "latest_google_play"));
                        p.versionCode = getInt(po, "versionCode", 0);
                        p.versionDirName = getStr(po, "versionDirName", "");
                        p.arch = getStr(po, "arch", "");
                        p.windowCustomSize = getBool(po, "windowCustomSize", false);
                        p.windowWidth = getInt(po, "windowWidth", 1280);
                        p.windowHeight = getInt(po, "windowHeight", 720);
                        p.dataDirCustom = getBool(po, "dataDirCustom", false);
                        p.dataDir = getStr(po, "dataDir", "");
                        p.texturePatch = getBool(po, "texturePatch", false);
                        p.forceOpenGLES = getBool(po, "forceOpenGLES", false);
                        p.disableFmod = getBool(po, "disableFmod", false);
                        p.emulateTouch = getBool(po, "emulateTouch", false);
                        p.softwareRendering = getBool(po, "softwareRendering", false);
                        p.extraArgs = getStr(po, "extraArgs", "");

                        if (json_object_has_member(po, "envVars")) {
                            JsonObject* envObj = json_object_get_object_member(po, "envVars");
                            GList* keys = json_object_get_members(envObj);
                            for (GList* l = keys; l != nullptr; l = l->next) {
                                const char* k = static_cast<const char*>(l->data);
                                const char* v = json_object_get_string_member(envObj, k);
                                if (k && v) p.envVars[k] = v;
                            }
                            g_list_free(keys);
                        }
                        if (json_object_has_member(po, "mods")) {
                            JsonArray* modsArr = json_object_get_array_member(po, "mods");
                            guint mlen = json_array_get_length(modsArr);
                            for (guint m = 0; m < mlen; ++m) {
                                const char* mv = json_array_get_string_element(modsArr, m);
                                if (mv) p.mods.emplace_back(mv);
                            }
                        }
                        m_profiles.push_back(std::move(p));
                    }
                }
            }
        }
        if (err) g_error_free(err);
        g_object_unref(parser);
    } else if (std::filesystem::exists(m_paths.profilesIniPath(), ec)) {
        importFromLegacyIni();
    }

    ensureDefaultProfile();
    return true;
}

bool ProfileManager::importFromLegacyIni() {
    std::ifstream in(m_paths.profilesIniPath());
    if (!in.is_open()) return false;

    std::string line;
    std::string currentGroup;
    std::map<std::string, std::map<std::string, std::string>> groups;
    while (std::getline(in, line)) {
        line = trim(line);
        if (line.empty() || line[0] == '#' || line[0] == ';') continue;
        if (line.front() == '[' && line.back() == ']') {
            currentGroup = line.substr(1, line.size() - 2);
            continue;
        }
        auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string key = trim(line.substr(0, eq));
        std::string val = trim(line.substr(eq + 1));
        if (currentGroup.empty()) {
            if (key == "selected") m_activeName = val;
        } else if (currentGroup != "Metadata") {
            groups[currentGroup][key] = val;
        }
    }

    for (const auto& [name, kv] : groups) {
        Profile p;
        p.name = name;
        p.nameLocked = (name == "Default");
        auto get = [&](const std::string& k) -> std::string {
            auto it = kv.find(k);
            return it != kv.end() ? it->second : "";
        };
        std::string ver = get("version");
        if (ver.rfind("lock ", 0) == 0) {
            p.versionType = VersionType::LockedCode;
            try { p.versionCode = std::stoi(ver.substr(5)); } catch (...) {}
        } else if (ver.rfind("dir ", 0) == 0) {
            p.versionType = VersionType::LockedDir;
            p.versionDirName = ver.substr(4);
        } else {
            p.versionType = VersionType::LatestGooglePlay;
        }
        p.arch = get("arch");
        p.dataDirCustom = (get("dataDirCustom") == "true");
        p.dataDir = get("dataDir");
        p.windowCustomSize = (get("windowCustomSize") == "true");
        try {
            if (!get("windowWidth").empty()) p.windowWidth = std::stoi(get("windowWidth"));
            if (!get("windowHeight").empty()) p.windowHeight = std::stoi(get("windowHeight"));
        } catch (...) {}
        p.texturePatch = (get("texturePatch") == "1");
        p.extraArgs = get("commandline");
        m_profiles.push_back(std::move(p));
    }
    return !m_profiles.empty();
}

bool ProfileManager::save() const {
    m_paths.ensureDirectories();

    JsonBuilder* b = json_builder_new();
    json_builder_begin_object(b);
    json_builder_set_member_name(b, "selected");
    json_builder_add_string_value(b, m_activeName.c_str());

    json_builder_set_member_name(b, "profiles");
    json_builder_begin_array(b);
    for (const auto& p : m_profiles) {
        json_builder_begin_object(b);
        json_builder_set_member_name(b, "name");
        json_builder_add_string_value(b, p.name.c_str());
        json_builder_set_member_name(b, "versionType");
        json_builder_add_string_value(b, versionTypeToStr(p.versionType).c_str());
        json_builder_set_member_name(b, "versionCode");
        json_builder_add_int_value(b, p.versionCode);
        json_builder_set_member_name(b, "versionDirName");
        json_builder_add_string_value(b, p.versionDirName.c_str());
        json_builder_set_member_name(b, "arch");
        json_builder_add_string_value(b, p.arch.c_str());
        json_builder_set_member_name(b, "windowCustomSize");
        json_builder_add_boolean_value(b, p.windowCustomSize);
        json_builder_set_member_name(b, "windowWidth");
        json_builder_add_int_value(b, p.windowWidth);
        json_builder_set_member_name(b, "windowHeight");
        json_builder_add_int_value(b, p.windowHeight);
        json_builder_set_member_name(b, "dataDirCustom");
        json_builder_add_boolean_value(b, p.dataDirCustom);
        json_builder_set_member_name(b, "dataDir");
        json_builder_add_string_value(b, p.dataDir.c_str());
        json_builder_set_member_name(b, "texturePatch");
        json_builder_add_boolean_value(b, p.texturePatch);
        json_builder_set_member_name(b, "forceOpenGLES");
        json_builder_add_boolean_value(b, p.forceOpenGLES);
        json_builder_set_member_name(b, "disableFmod");
        json_builder_add_boolean_value(b, p.disableFmod);
        json_builder_set_member_name(b, "emulateTouch");
        json_builder_add_boolean_value(b, p.emulateTouch);
        json_builder_set_member_name(b, "softwareRendering");
        json_builder_add_boolean_value(b, p.softwareRendering);
        json_builder_set_member_name(b, "extraArgs");
        json_builder_add_string_value(b, p.extraArgs.c_str());

        json_builder_set_member_name(b, "envVars");
        json_builder_begin_object(b);
        for (const auto& [k, v] : p.envVars) {
            json_builder_set_member_name(b, k.c_str());
            json_builder_add_string_value(b, v.c_str());
        }
        json_builder_end_object(b);

        json_builder_set_member_name(b, "mods");
        json_builder_begin_array(b);
        for (const auto& m : p.mods) {
            json_builder_add_string_value(b, m.c_str());
        }
        json_builder_end_array(b);

        json_builder_end_object(b);
    }
    json_builder_end_array(b);
    json_builder_end_object(b);

    JsonGenerator* gen = json_generator_new();
    json_generator_set_pretty(gen, TRUE);
    JsonNode* root = json_builder_get_root(b);
    json_generator_set_root(gen, root);

    GError* err = nullptr;
    gboolean ok = json_generator_to_file(gen, m_paths.profilesJsonPath().c_str(), &err);
    if (err) g_error_free(err);

    json_node_free(root);
    g_object_unref(gen);
    g_object_unref(b);
    return ok == TRUE;
}

Profile* ProfileManager::activeProfile() {
    auto* p = findByName(m_activeName);
    return p ? p : (m_profiles.empty() ? nullptr : &m_profiles.front());
}

const Profile* ProfileManager::activeProfile() const {
    const auto* p = findByName(m_activeName);
    return p ? p : (m_profiles.empty() ? nullptr : &m_profiles.front());
}

Profile* ProfileManager::findByName(const std::string& name) {
    for (auto& p : m_profiles) {
        if (p.name == name) return &p;
    }
    return nullptr;
}

const Profile* ProfileManager::findByName(const std::string& name) const {
    for (const auto& p : m_profiles) {
        if (p.name == name) return &p;
    }
    return nullptr;
}

bool ProfileManager::setActiveProfile(const std::string& name) {
    if (!findByName(name)) return false;
    m_activeName = name;
    save();
    return true;
}

bool ProfileManager::addProfile(Profile profile) {
    if (!isValidName(profile.name) || findByName(profile.name)) {
        return false;
    }
    m_profiles.push_back(std::move(profile));
    return save();
}

bool ProfileManager::updateProfile(const std::string& originalName, const Profile& updated) {
    if (!isValidName(updated.name)) return false;
    auto* existing = findByName(originalName);
    if (!existing) return false;
    if (originalName != updated.name) {
        if (existing->nameLocked || findByName(updated.name)) return false;
    }
    bool wasLocked = existing->nameLocked;
    *existing = updated;
    existing->nameLocked = wasLocked;
    if (m_activeName == originalName) {
        m_activeName = existing->name;
    }
    return save();
}

bool ProfileManager::deleteProfile(const std::string& name) {
    auto it = std::find_if(m_profiles.begin(), m_profiles.end(),
                           [&](const Profile& p) { return p.name == name; });
    if (it == m_profiles.end() || it->nameLocked || m_profiles.size() <= 1) {
        return false;
    }
    m_profiles.erase(it);
    if (m_activeName == name) {
        m_activeName = m_profiles.front().name;
    }
    return save();
}

} // namespace bedrock
