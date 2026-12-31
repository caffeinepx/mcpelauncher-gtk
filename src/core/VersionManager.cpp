#include "core/VersionManager.hpp"

#include <algorithm>
#include <axml/axml_file.h>
#include <axml/axml_parser.h>
#include <fstream>
#include <glib.h>
#include <json-glib/json-glib.h>
#include <libsoup/soup.h>
#include <map>
#include <mcpelauncher/apkinfo.h>
#include <mcpelauncher/minecraft_extract_utils.h>
#include <mcpelauncher/zip_extractor.h>
#include <thread>

namespace fs = std::filesystem;

namespace bedrock {

namespace {

constexpr const char* kVersionDbBaseUrl =
    "https://raw.githubusercontent.com/minecraft-linux/mcpelauncher-versiondb/master";

struct IdleInvoke {
    std::function<void()> fn;
};

void invokeOnMainLoop(std::function<void()> fn) {
    auto* payload = new IdleInvoke{std::move(fn)};
    g_idle_add([](gpointer data) -> gboolean {
        auto* p = static_cast<IdleInvoke*>(data);
        if (p->fn) p->fn();
        delete p;
        return G_SOURCE_REMOVE;
    }, payload);
}

std::string trimStr(const std::string& s) {
    auto b = s.find_first_not_of(" \t\r\n");
    if (b == std::string::npos) return "";
    auto e = s.find_last_not_of(" \t\r\n");
    return s.substr(b, e - b + 1);
}

struct IniVersionEntry {
    std::string versionName;
    int versionCode = 0;
};

std::map<std::string, IniVersionEntry> readVersionsIni(const fs::path& iniPath) {
    std::map<std::string, IniVersionEntry> out;
    std::ifstream in(iniPath);
    if (!in.is_open()) return out;

    std::string line, section;
    while (std::getline(in, line)) {
        line = trimStr(line);
        if (line.empty() || line[0] == '#' || line[0] == ';') continue;
        if (line.front() == '[' && line.back() == ']') {
            section = line.substr(1, line.size() - 2);
            continue;
        }
        if (section.empty()) continue;
        auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string key = trimStr(line.substr(0, eq));
        std::string val = trimStr(line.substr(eq + 1));
        if (key == "versionName" && !val.empty()) {
            out[section].versionName = val;
        } else if (key == "versionCode" && !val.empty()) {
            try { out[section].versionCode = std::stoi(val); } catch (...) {}
        }
    }
    return out;
}

} // namespace

VersionManager::VersionManager(const PathManager& paths) : m_paths(paths) {
    scanInstalled();
}

std::vector<std::string> VersionManager::detectArchs(const fs::path& dir) {
    std::vector<std::string> archs;
    const char* known[] = {"x86_64", "x86", "arm64-v8a", "armeabi-v7a"};
    std::error_code ec;
    for (const char* a : known) {
        if (fs::exists(dir / "lib" / a / "libminecraftpe.so", ec)) {
            archs.emplace_back(a);
        }
    }
    return archs;
}

bool VersionManager::parseManifestFromDirectory(const fs::path& dir,
                                                std::string& outVersionName,
                                                int& outVersionCode) {
    std::error_code ec;
    fs::path manifest = dir / "AndroidManifest.xml";
    if (!fs::exists(manifest, ec)) return false;

    try {
        std::ifstream file(manifest, std::ios::binary);
        if (!file.is_open()) return false;
        std::vector<char> data((std::istreambuf_iterator<char>(file)),
                               std::istreambuf_iterator<char>());
        if (data.empty()) return false;
        axml::AXMLFile axmlFile(data.data(), data.size());
        axml::AXMLParser parser(axmlFile);
        ApkInfo info = ApkInfo::fromXml(parser);
        if (!info.versionName.empty()) {
            outVersionName = info.versionName;
            outVersionCode = info.versionCode;
            return true;
        }
    } catch (...) {
    }
    return false;
}

void VersionManager::scanInstalled() {
    m_installed.clear();
    std::error_code ec;
    auto base = m_paths.versionsDir();
    if (!fs::exists(base, ec)) return;

    fs::path iniPath = base / "versions.ini";
    auto iniMeta = readVersionsIni(iniPath);

    for (const auto& entry : fs::directory_iterator(base, ec)) {
        if (!entry.is_directory(ec)) continue;
        std::string dirName = entry.path().filename().string();
        if (dirName.rfind("temp-", 0) == 0) continue;

        auto archs = detectArchs(entry.path());
        if (archs.empty() && !fs::exists(entry.path() / "AndroidManifest.xml", ec)) {
            continue;
        }

        InstalledVersion ver;
        ver.directoryName = dirName;
        ver.fullPath = entry.path().string();
        ver.archs = std::move(archs);
        ver.versionName = dirName;
        parseManifestFromDirectory(entry.path(), ver.versionName, ver.versionCode);

        // Fallback to versions.ini metadata if AndroidManifest.xml lacked version info
        if (auto it = iniMeta.find(dirName); it != iniMeta.end()) {
            if (ver.versionCode == 0 && it->second.versionCode != 0) {
                ver.versionCode = it->second.versionCode;
            }
            if (ver.versionName == dirName && !it->second.versionName.empty()) {
                ver.versionName = it->second.versionName;
            }
        }

        ver.sizeBytes = PathManager::directorySize(entry.path());
        m_installed.push_back(std::move(ver));
    }

    std::sort(m_installed.begin(), m_installed.end(),
              [](const InstalledVersion& a, const InstalledVersion& b) {
                  if (a.versionCode != b.versionCode) return a.versionCode > b.versionCode;
                  return a.versionName > b.versionName;
              });

    // Keep versions.ini in 1:1 sync with official mcpelauncher-ui-qt
    bool needsIniSync = (!fs::exists(iniPath, ec) || fs::file_size(iniPath, ec) == 0 ||
                         iniMeta.size() != m_installed.size());
    if (!needsIniSync) {
        for (const auto& v : m_installed) {
            auto it = iniMeta.find(v.directoryName);
            if (it == iniMeta.end() || it->second.versionCode != v.versionCode ||
                it->second.versionName != v.versionName) {
                needsIniSync = true;
                break;
            }
        }
    }
    if (needsIniSync && !m_installed.empty()) {
        saveVersionsIni();
    }
}

bool VersionManager::saveVersionsIni() const {
    std::error_code ec;
    auto base = m_paths.versionsDir();
    fs::create_directories(base, ec);
    fs::path iniPath = base / "versions.ini";
    fs::path tmpPath = base / "versions.ini.tmp";

    std::ofstream out(tmpPath, std::ios::trunc);
    if (!out.is_open()) return false;

    for (std::size_t idx = 0; idx < m_installed.size(); ++idx) {
        const auto& v = m_installed[idx];
        if (idx > 0) out << "\n";
        out << "[" << v.directoryName << "]\n";
        std::vector<std::string> archs = v.archs;
        if (archs.empty()) archs.push_back(m_paths.primaryAbi());
        for (std::size_t i = 0; i < archs.size(); ++i) {
            out << "codes\\" << (i + 1) << "\\arch=" << archs[i] << "\n";
            out << "codes\\" << (i + 1) << "\\code=" << v.versionCode << "\n";
        }
        out << "codes\\size=" << archs.size() << "\n";
        out << "versionCode=" << v.versionCode << "\n";
        out << "versionName=" << v.versionName << "\n";
    }
    out.close();
    if (!out.good()) return false;

    fs::rename(tmpPath, iniPath, ec);
    return !ec;
}

const InstalledVersion* VersionManager::findByDirName(const std::string& dirName) const {
    for (const auto& v : m_installed) {
        if (v.directoryName == dirName) return &v;
    }
    return nullptr;
}

const InstalledVersion* VersionManager::findByCode(int code) const {
    if (code <= 0) return nullptr;
    for (const auto& v : m_installed) {
        if (v.versionCode == code ||
            (code > 1000000000 && v.versionCode == code - 1000000000) ||
            (v.versionCode > 1000000000 && v.versionCode - 1000000000 == code)) {
            return &v;
        }
    }
    return nullptr;
}

const InstalledVersion* VersionManager::latestInstalled() const {
    return m_installed.empty() ? nullptr : &m_installed.front();
}

bool VersionManager::deleteVersion(const std::string& dirName) {
    if (dirName.empty() || dirName.find("..") != std::string::npos) return false;
    std::error_code ec;
    fs::path target = m_paths.versionsDir() / dirName;
    if (!fs::exists(target, ec)) return false;
    fs::remove_all(target, ec);
    scanInstalled();
    saveVersionsIni();
    return !ec;
}

void VersionManager::importApksAsync(std::vector<std::string> apkPaths,
                                     ProgressCallback onProgress,
                                     CompletionCallback onDone,
                                     int expectedVersionCode) {
    if (apkPaths.empty()) {
        if (onDone) onDone(false, "No APK files selected.");
        return;
    }

    fs::path versionsRoot = m_paths.versionsDir();
    std::thread([this, versionsRoot, apkPaths = std::move(apkPaths),
                 onProgress = std::move(onProgress),
                 onDone = std::move(onDone),
                 expectedVersionCode]() {
        try {
            std::error_code ec;
            fs::create_directories(versionsRoot, ec);

            std::string versionName;
            int versionCode = expectedVersionCode;

            // Inspect APK manifest first to determine target folder name
            for (const auto& apkPath : apkPaths) {
                try {
                    ZipExtractor extractor(apkPath);
                    auto manifestBytes = extractor.readFile("AndroidManifest.xml");
                    if (!manifestBytes.empty()) {
                        axml::AXMLFile axmlFile(manifestBytes.data(), manifestBytes.size());
                        axml::AXMLParser parser(axmlFile);
                        ApkInfo info = ApkInfo::fromXml(parser);
                        if (!info.versionName.empty()) {
                            versionName = info.versionName;
                            if (info.versionCode > 0) versionCode = info.versionCode;
                            break;
                        }
                    }
                } catch (...) {
                }
            }

            if (versionName.empty()) {
                versionName = fs::path(apkPaths.front()).stem().string();
            }

            fs::path targetDir = versionsRoot / versionName;
            fs::create_directories(targetDir, ec);

            std::size_t totalFiles = apkPaths.size();
            for (std::size_t idx = 0; idx < totalFiles; ++idx) {
                const auto& apkPath = apkPaths[idx];
                std::string label = "Extracting " + fs::path(apkPath).filename().string() + "...";
                if (onProgress) {
                    double baseFrac = static_cast<double>(idx) / static_cast<double>(totalFiles);
                    invokeOnMainLoop([onProgress, baseFrac, label]() {
                        onProgress(baseFrac, label);
                    });
                }

                ZipExtractor extractor(apkPath);
                bool includeManifest = (idx == 0);
                extractor.extractTo(
                    MinecraftExtractUtils::filterMinecraftFiles(targetDir.string(), includeManifest),
                    [onProgress, idx, totalFiles, label](size_t cur, size_t max,
                                                         ZipExtractor::FileHandle const&,
                                                         size_t, size_t) {
                        if (!onProgress || max == 0) return;
                        double localFrac = static_cast<double>(cur) / static_cast<double>(max);
                        double overall = (static_cast<double>(idx) + localFrac) / static_cast<double>(totalFiles);
                        invokeOnMainLoop([onProgress, overall, label]() {
                            onProgress(overall, label);
                        });
                    });
            }

            if (!MinecraftExtractUtils::checkMinecraftLibFile(targetDir.string())) {
                invokeOnMainLoop([this, onDone, versionName]() {
                    scanInstalled();
                    saveVersionsIni();
                    if (onDone) {
                        onDone(false, "Extracted " + versionName +
                                          ", but no compatible native libminecraftpe.so was found for this CPU architecture.");
                    }
                });
                return;
            }

            invokeOnMainLoop([this, onDone, versionName, versionCode]() {
                scanInstalled();
                for (auto& v : m_installed) {
                    if (v.directoryName == versionName && v.versionCode == 0 && versionCode > 0) {
                        v.versionCode = versionCode;
                    }
                }
                saveVersionsIni();
                if (onDone) {
                    std::string msg = "Imported Minecraft " + versionName;
                    if (versionCode > 0) msg += " (code " + std::to_string(versionCode) + ")";
                    onDone(true, msg);
                }
            });
        } catch (const std::exception& ex) {
            std::string err = ex.what();
            invokeOnMainLoop([onDone, err]() {
                if (onDone) onDone(false, "APK import failed: " + err);
            });
        }
    }).detach();
}

void VersionManager::fetchRemoteCatalogAsync(const std::string& arch, RemoteListCallback onDone) {
    std::string targetArch = (arch.empty() || arch == "auto") ? m_paths.primaryAbi() : arch;
    std::string url = std::string(kVersionDbBaseUrl) + "/versions." + targetArch + ".json.min";

    struct FetchCtx {
        SoupSession* session;
        std::string arch;
        RemoteListCallback cb;
    };

    SoupSession* session = soup_session_new();
    SoupMessage* msg = soup_message_new("GET", url.c_str());
    auto* ctx = new FetchCtx{session, targetArch, std::move(onDone)};

    soup_session_send_and_read_async(
        session, msg, G_PRIORITY_DEFAULT, nullptr,
        [](GObject* source, GAsyncResult* res, gpointer userData) {
            auto* c = static_cast<FetchCtx*>(userData);
            GError* err = nullptr;
            GBytes* bytes = soup_session_send_and_read_finish(SOUP_SESSION(source), res, &err);
            std::vector<RemoteVersion> list;

            if (err || !bytes) {
                std::string emsg = err ? err->message : "Failed to fetch version database";
                if (err) g_error_free(err);
                if (c->cb) c->cb(false, {}, emsg);
                g_object_unref(c->session);
                delete c;
                return;
            }

            gsize size = 0;
            const char* data = static_cast<const char*>(g_bytes_get_data(bytes, &size));
            JsonParser* parser = json_parser_new();
            GError* jerr = nullptr;
            if (json_parser_load_from_data(parser, data, static_cast<gssize>(size), &jerr)) {
                JsonNode* root = json_parser_get_root(parser);
                if (root && JSON_NODE_HOLDS_ARRAY(root)) {
                    JsonArray* arr = json_node_get_array(root);
                    guint len = json_array_get_length(arr);
                    for (guint i = 0; i < len; ++i) {
                        JsonArray* entry = json_array_get_array_element(arr, i);
                        if (!entry || json_array_get_length(entry) < 2) continue;
                        RemoteVersion rv;
                        rv.versionCode = static_cast<int>(json_array_get_int_element(entry, 0));
                        const char* vname = json_array_get_string_element(entry, 1);
                        rv.versionName = vname ? vname : "";
                        if (json_array_get_length(entry) >= 3) {
                            rv.isBeta = (json_array_get_int_element(entry, 2) != 0);
                        }
                        rv.arch = c->arch;
                        if (!rv.versionName.empty()) list.push_back(std::move(rv));
                    }
                }
            }
            if (jerr) g_error_free(jerr);
            g_object_unref(parser);
            g_bytes_unref(bytes);

            // Preserve upstream mcpelauncher-versiondb chronological order (newest first)
            std::reverse(list.begin(), list.end());
            if (c->cb) c->cb(true, std::move(list), "");
            g_object_unref(c->session);
            delete c;
        },
        ctx);
    g_object_unref(msg);
}

} // namespace bedrock
