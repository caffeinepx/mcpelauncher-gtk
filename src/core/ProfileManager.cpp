#include "core/ProfileManager.hpp"

#include "core/ModManager.hpp"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <json-glib/json-glib.h>
#include <sstream>

namespace fs = std::filesystem;

namespace bedrock {

namespace {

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

// Unescape Qt QSettings::IniFormat string values (e.g. \"Adreno (TM) 710\")
std::string unescapeIniValue(const std::string& raw) {
    std::string s = raw;
    if (s.size() >= 2 && s.front() == '"' && s.back() == '"') {
        s = s.substr(1, s.size() - 2);
    }
    std::string out;
    out.reserve(s.size());
    for (std::size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '\\' && i + 1 < s.size()) {
            char next = s[i + 1];
            if (next == '"' || next == '\\') {
                out.push_back(next);
                ++i;
                continue;
            }
        }
        out.push_back(s[i]);
    }
    return out;
}

// Escape string values for Qt QSettings::IniFormat
std::string escapeIniValue(const std::string& val) {
    std::string out;
    out.reserve(val.size());
    for (char c : val) {
        if (c == '"' || c == '\\') out.push_back('\\');
        out.push_back(c);
    }
    return out;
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
        p.dataDir = m_paths.dataDir().string();
        m_profiles.insert(m_profiles.begin(), std::move(p));
    } else {
        def->nameLocked = true;
    }
    if (!findByName(m_activeName)) {
        m_activeName = "Default";
    }
}

bool ProfileManager::isValidName(const std::string& name) {
    return !name.empty() && name != "General" && name != "Metadata" &&
           name.find('/') == std::string::npos && name.find('\\') == std::string::npos;
}

bool ProfileManager::load() {
    m_profiles.clear();
    m_activeName = "Default";

    std::error_code ec;
    if (fs::exists(m_paths.profilesIniPath(), ec)) {
        loadFromIni();
    } else if (fs::exists(m_paths.profilesJsonPath(), ec)) {
        loadFromLegacyJson();
        ensureDefaultProfile();
        save();
        return true;
    }

    ensureDefaultProfile();
    return true;
}

bool ProfileManager::loadFromIni() {
    std::ifstream in(m_paths.profilesIniPath());
    if (!in.is_open()) return false;

    std::string line;
    std::string currentGroup;
    std::vector<std::string> groupOrder;
    std::map<std::string, std::map<std::string, std::string>> groups;

    while (std::getline(in, line)) {
        line = trim(line);
        if (line.empty() || line[0] == '#' || line[0] == ';') continue;
        if (line.front() == '[' && line.back() == ']') {
            currentGroup = line.substr(1, line.size() - 2);
            if (currentGroup != "General" && currentGroup != "Metadata" &&
                groups.find(currentGroup) == groups.end()) {
                groupOrder.push_back(currentGroup);
            }
            continue;
        }
        auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string key = trim(line.substr(0, eq));
        std::string val = trim(line.substr(eq + 1));
        if (currentGroup.empty() || currentGroup == "General") {
            if (key == "selected" && !val.empty()) {
                m_activeName = unescapeIniValue(val);
            }
        } else if (currentGroup != "Metadata") {
            groups[currentGroup][key] = val;
        }
    }

    for (const auto& name : groupOrder) {
        const auto& kv = groups[name];
        Profile p;
        p.name = name;
        p.nameLocked = (name == "Default");
        auto get = [&](const std::string& k) -> std::string {
            auto it = kv.find(k);
            return it != kv.end() ? unescapeIniValue(it->second) : "";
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
        p.account = get("account").empty() ? "Store" : get("account");
        p.backend = get("backend");
        p.dataDirCustom = (get("dataDirCustom") == "true");
        p.dataDir = get("dataDir");
        if (p.dataDir.empty()) p.dataDir = m_paths.dataDir().string();
        p.windowCustomSize = (get("windowCustomSize") == "true");
        try {
            if (!get("windowWidth").empty()) p.windowWidth = std::stoi(get("windowWidth"));
            if (!get("windowHeight").empty()) p.windowHeight = std::stoi(get("windowHeight"));
        } catch (...) {}
        p.texturePatch = (get("texturePatch") == "1" || get("texturePatch") == "true");
        p.forceOpenGLES = (get("forceOpenGLES") == "true" || get("forceOpenGLES") == "1");
        p.disableFmod = (get("disableFmod") == "true" || get("disableFmod") == "1");
        p.emulateTouch = (get("emulateTouch") == "true" || get("emulateTouch") == "1");
        p.softwareRendering = (get("softwareRendering") == "true" || get("softwareRendering") == "1");
        p.extraArgs = get("commandline");

        // Parse QSettings array: env\size, env\1\name, env\1\value
        int envSize = 0;
        try {
            if (!get("env\\size").empty()) envSize = std::stoi(get("env\\size"));
        } catch (...) {}
        for (int i = 1; i <= envSize; ++i) {
            std::string k = get("env\\" + std::to_string(i) + "\\name");
            std::string v = get("env\\" + std::to_string(i) + "\\value");
            if (!k.empty()) p.envVars[k] = v;
        }

        // Parse QSettings array: mods\size, mods\1\path
        int modsSize = 0;
        try {
            if (!get("mods\\size").empty()) modsSize = std::stoi(get("mods\\size"));
        } catch (...) {}
        for (int i = 1; i <= modsSize; ++i) {
            std::string mp = get("mods\\" + std::to_string(i) + "\\path");
            if (!mp.empty()) p.mods.push_back(std::move(mp));
        }

        m_profiles.push_back(std::move(p));
    }
    return !m_profiles.empty();
}

bool ProfileManager::loadFromLegacyJson() {
    auto jsonPath = m_paths.profilesJsonPath();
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
                    p.dataDir = getStr(po, "dataDir", m_paths.dataDir().string());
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
    return !m_profiles.empty();
}

bool ProfileManager::save() const {
    m_paths.ensureDirectories();
    fs::path iniPath = m_paths.profilesIniPath();
    fs::path tmpPath = iniPath;
    tmpPath += ".tmp";

    std::ofstream out(tmpPath, std::ios::trunc);
    if (!out.is_open()) return false;

    out << "[General]\n";
    out << "selected=" << escapeIniValue(m_activeName) << "\n";

    for (const auto& p : m_profiles) {
        out << "\n[" << p.name << "]\n";
        out << "account=" << escapeIniValue(p.account) << "\n";
        out << "arch=" << escapeIniValue(p.arch) << "\n";
        out << "backend=" << escapeIniValue(p.backend) << "\n";
        out << "commandline=" << escapeIniValue(p.extraArgs) << "\n";
        out << "dataDir=" << escapeIniValue(p.dataDir.empty() ? m_paths.dataDir().string() : p.dataDir) << "\n";
        out << "dataDirCustom=" << (p.dataDirCustom ? "true" : "false") << "\n";

        int envIdx = 0;
        for (const auto& [k, v] : p.envVars) {
            ++envIdx;
            out << "env\\" << envIdx << "\\name=" << escapeIniValue(k) << "\n";
            out << "env\\" << envIdx << "\\value=" << escapeIniValue(v) << "\n";
        }
        out << "env\\size=" << envIdx << "\n";

        for (std::size_t i = 0; i < p.mods.size(); ++i) {
            out << "mods\\" << (i + 1) << "\\path=" << escapeIniValue(p.mods[i]) << "\n";
        }
        out << "mods\\size=" << p.mods.size() << "\n";

        out << "texturePatch=" << (p.texturePatch ? "1" : "0") << "\n";

        if (p.versionType == VersionType::LockedCode && p.versionCode > 0) {
            out << "version=lock " << p.versionCode << "\n";
        } else if (p.versionType == VersionType::LockedDir && !p.versionDirName.empty()) {
            out << "version=dir " << escapeIniValue(p.versionDirName) << "\n";
        } else {
            out << "version=googleplay\n";
        }

        out << "windowCustomSize=" << (p.windowCustomSize ? "true" : "false") << "\n";
        out << "windowHeight=" << p.windowHeight << "\n";
        out << "windowWidth=" << p.windowWidth << "\n";

        // GTK-specific extra compatibility flags (harmlessly ignored by Qt6)
        if (p.forceOpenGLES) out << "forceOpenGLES=true\n";
        if (p.disableFmod) out << "disableFmod=true\n";
        if (p.emulateTouch) out << "emulateTouch=true\n";
        if (p.softwareRendering) out << "softwareRendering=true\n";
    }

    out.close();
    if (!out.good()) return false;

    std::error_code ec;
    fs::rename(tmpPath, iniPath, ec);
    return !ec;
}

bool ProfileManager::pruneMissingMods(const ModManager& mods) {
    bool changed = false;
    for (auto& p : m_profiles) {
        std::vector<std::string> cleaned;
        auto resolved = mods.resolveEnabledModDirs(p.mods);
        for (auto& dir : resolved) {
            if (!dir.empty() && dir.back() != '/') dir.push_back('/');
            if (std::find(cleaned.begin(), cleaned.end(), dir) == cleaned.end()) {
                cleaned.push_back(std::move(dir));
            }
        }
        if (cleaned != p.mods) {
            p.mods = std::move(cleaned);
            changed = true;
        }
    }
    if (changed) save();
    return changed;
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
