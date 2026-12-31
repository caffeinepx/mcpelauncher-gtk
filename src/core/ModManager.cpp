#include "core/ModManager.hpp"

#include <algorithm>
#include <cctype>
#include <curl/curl.h>
#include <fstream>
#include <glib.h>
#include <json-glib/json-glib.h>
#include <libsoup/soup.h>
#include <mcpelauncher/zip_extractor.h>
#include <thread>

namespace fs = std::filesystem;

namespace bedrock {

namespace {

constexpr const char* kModDbUrl =
    "https://raw.githubusercontent.com/minecraft-linux/mcpelauncher-moddb/main/moddb.json";

struct IdleTask {
    std::function<void()> fn;
};

void runOnMainLoop(std::function<void()> fn) {
    auto* t = new IdleTask{std::move(fn)};
    g_idle_add([](gpointer data) -> gboolean {
        auto* p = static_cast<IdleTask*>(data);
        if (p->fn) p->fn();
        delete p;
        return G_SOURCE_REMOVE;
    }, t);
}

std::string sanitizeFilename(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (unsigned char c : s) {
        if (std::isalnum(c) || c == '-' || c == '_') out.push_back(static_cast<char>(c));
        else out.push_back('_');
    }
    return out.empty() ? "mod" : out;
}

std::string getJsonStr(JsonObject* obj, const char* key) {
    if (!obj || !json_object_has_member(obj, key)) return "";
    JsonNode* n = json_object_get_member(obj, key);
    if (!n || !JSON_NODE_HOLDS_VALUE(n)) return "";
    const char* v = json_node_get_string(n);
    return v ? std::string(v) : "";
}

struct CurlWriteCtx {
    std::ofstream* out = nullptr;
    std::function<void(double)> onProgress;
};

size_t curlWriteFn(char* ptr, size_t size, size_t nmemb, void* userdata) {
    auto* ctx = static_cast<CurlWriteCtx*>(userdata);
    size_t n = size * nmemb;
    ctx->out->write(ptr, static_cast<std::streamsize>(n));
    return ctx->out->good() ? n : 0;
}

int curlProgressFn(void* clientp, curl_off_t dltotal, curl_off_t dlnow, curl_off_t, curl_off_t) {
    auto* ctx = static_cast<CurlWriteCtx*>(clientp);
    if (ctx->onProgress && dltotal > 0) {
        ctx->onProgress(static_cast<double>(dlnow) / static_cast<double>(dltotal));
    }
    return 0;
}

bool isZipFile(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    char hdr[4] = {0};
    in.read(hdr, 4);
    return in.gcount() == 4 && hdr[0] == 'P' && hdr[1] == 'K' && hdr[2] == 3 && hdr[3] == 4;
}

} // namespace

ModManager::ModManager(const PathManager& paths) : m_paths(paths) {
    scan();
}

std::string ModManager::modFolderPath(const std::string& name,
                                      const std::string& version,
                                      const std::string& arch) const {
    return (m_paths.modsDir() / name / version / arch).string();
}

bool ModManager::isModInstalled(const std::string& name,
                                const std::string& version,
                                const std::string& arch) const {
    std::error_code ec;
    return fs::exists(modFolderPath(name, version, arch), ec);
}

bool ModManager::isAnyVersionInstalled(const std::string& name) const {
    for (const auto& m : m_mods) {
        if (m.name == name) return true;
    }
    return false;
}

bool ModManager::isModEnabledInProfile(const std::vector<std::string>& profileMods, const ModEntry& mod) {
    for (const auto& entry : profileMods) {
        if (entry == mod.id || entry == mod.fullPath || entry == mod.fullPath + "/") {
            return true;
        }
    }
    return false;
}

void ModManager::setModEnabledInProfile(std::vector<std::string>& profileMods,
                                        const ModEntry& mod,
                                        bool enabled,
                                        const std::string& modsRootPrefix) {
    // Remove any existing entry for this mod (or other versions of same mod if prefix given)
    profileMods.erase(
        std::remove_if(profileMods.begin(), profileMods.end(), [&](const std::string& e) {
            if (e == mod.id || e == mod.fullPath || e == mod.fullPath + "/") return true;
            if (!modsRootPrefix.empty()) {
                std::string relPrefix = mod.name + "/";
                std::string absPrefix = modsRootPrefix + "/" + mod.name + "/";
                if (e.rfind(relPrefix, 0) == 0 || e.rfind(absPrefix, 0) == 0) return true;
            }
            return false;
        }),
        profileMods.end());

    if (enabled) {
        std::string canonical = mod.fullPath;
        if (!canonical.empty() && canonical.back() != '/') canonical.push_back('/');
        profileMods.push_back(std::move(canonical));
    }
}

void ModManager::scan() {
    m_mods.clear();
    std::error_code ec;
    auto root = m_paths.modsDir();
    if (!fs::exists(root, ec)) return;

    // 1) Upstream structure: mods/<name>/<version>/<arch>/mod.json
    for (const auto& nameEntry : fs::directory_iterator(root, ec)) {
        if (!nameEntry.is_directory(ec)) {
            if (nameEntry.path().extension() == ".so") {
                ModEntry m;
                m.id = nameEntry.path().filename().string();
                m.name = nameEntry.path().stem().string();
                m.version = "local";
                m.arch = m_paths.primaryAbi();
                m.fullPath = root.string();
                m.description = "Shared library mod (.so)";
                m_mods.push_back(std::move(m));
            }
            continue;
        }

        bool foundNested = false;
        for (const auto& verEntry : fs::directory_iterator(nameEntry.path(), ec)) {
            if (!verEntry.is_directory(ec)) continue;
            for (const auto& archEntry : fs::directory_iterator(verEntry.path(), ec)) {
                if (!archEntry.is_directory(ec)) continue;
                foundNested = true;
                ModEntry m;
                m.name = nameEntry.path().filename().string();
                m.version = verEntry.path().filename().string();
                m.arch = archEntry.path().filename().string();
                m.id = m.name + "/" + m.version + "/" + m.arch;
                m.fullPath = archEntry.path().string();

                fs::path modJson = archEntry.path() / "mod.json";
                if (fs::exists(modJson, ec)) {
                    JsonParser* parser = json_parser_new();
                    if (json_parser_load_from_file(parser, modJson.c_str(), nullptr)) {
                        JsonNode* node = json_parser_get_root(parser);
                        if (node && JSON_NODE_HOLDS_OBJECT(node)) {
                            JsonObject* obj = json_node_get_object(node);
                            JsonObject* meta = obj;
                            if (json_object_has_member(obj, "metadata")) {
                                JsonNode* mn = json_object_get_member(obj, "metadata");
                                if (mn && JSON_NODE_HOLDS_OBJECT(mn)) {
                                    meta = json_node_get_object(mn);
                                }
                            }
                            m.description = getJsonStr(meta, "description");
                            m.imageUrl = getJsonStr(meta, "image");
                            m.homepageUrl = getJsonStr(meta, "url");
                        }
                    }
                    g_object_unref(parser);
                }
                if (m.description.empty()) {
                    m.description = m.version + " • " + m.arch;
                }
                m_mods.push_back(std::move(m));
            }
        }

        if (!foundNested) {
            bool hasSo = false;
            for (const auto& f : fs::directory_iterator(nameEntry.path(), ec)) {
                if (f.path().extension() == ".so") {
                    hasSo = true;
                    break;
                }
            }
            if (hasSo) {
                ModEntry m;
                m.id = nameEntry.path().filename().string();
                m.name = m.id;
                m.version = "local";
                m.arch = m_paths.primaryAbi();
                m.fullPath = nameEntry.path().string();
                m.description = "Local mod folder";
                m_mods.push_back(std::move(m));
            }
        }
    }

    std::sort(m_mods.begin(), m_mods.end(),
              [](const ModEntry& a, const ModEntry& b) {
                  if (a.name != b.name) return a.name < b.name;
                  return a.version > b.version;
              });
}

bool ModManager::installModFile(const std::string& sourcePath, std::string& outError) {
    std::error_code ec;
    fs::path src(sourcePath);
    if (!fs::exists(src, ec)) {
        outError = "Selected file does not exist.";
        return false;
    }

    m_paths.ensureDirectories();
    std::string stem = src.stem().string();
    std::string abi = m_paths.primaryAbi();
    fs::path destDir = m_paths.modsDir() / stem / "1.0.0" / abi;
    fs::create_directories(destDir, ec);
    if (ec) {
        outError = "Failed to create mod directory: " + ec.message();
        return false;
    }

    fs::copy_file(src, destDir / src.filename(), fs::copy_options::overwrite_existing, ec);
    if (ec) {
        outError = "Failed to copy mod file: " + ec.message();
        return false;
    }

    scan();
    return true;
}

bool ModManager::removeMod(const std::string& id) {
    std::error_code ec;
    fs::path modsRoot = m_paths.modsDir();
    for (const auto& m : m_mods) {
        if (m.id == id) {
            fs::path target(m.fullPath);
            fs::remove_all(target, ec);
            // Clean up empty parent <version> and <name> folders
            fs::path cur = target.parent_path();
            while (cur != modsRoot && cur.string().rfind(modsRoot.string(), 0) == 0) {
                std::error_code emptyEc;
                if (fs::exists(cur, emptyEc) && fs::is_empty(cur, emptyEc)) {
                    fs::remove(cur, emptyEc);
                    cur = cur.parent_path();
                } else {
                    break;
                }
            }
            scan();
            return !ec;
        }
    }
    return false;
}

bool ModManager::removeModVersion(const std::string& name,
                                  const std::string& version,
                                  const std::string& arch) {
    std::error_code ec;
    fs::path target = modFolderPath(name, version, arch);
    fs::remove_all(target, ec);
    fs::path modsRoot = m_paths.modsDir();
    fs::path cur = target.parent_path();
    while (cur != modsRoot && cur.string().rfind(modsRoot.string(), 0) == 0) {
        std::error_code emptyEc;
        if (fs::exists(cur, emptyEc) && fs::is_empty(cur, emptyEc)) {
            fs::remove(cur, emptyEc);
            cur = cur.parent_path();
        } else {
            break;
        }
    }
    scan();
    return !ec;
}

std::vector<std::string> ModManager::resolveEnabledModDirs(
    const std::vector<std::string>& enabledIds) const {
    std::vector<std::string> dirs;
    std::error_code ec;
    for (const auto& id : enabledIds) {
        if (id.empty()) continue;
        bool matched = false;
        for (const auto& m : m_mods) {
            if (m.id == id || m.name == id || m.fullPath == id || m.fullPath + "/" == id) {
                if (fs::is_directory(m.fullPath, ec) &&
                    std::find(dirs.begin(), dirs.end(), m.fullPath) == dirs.end()) {
                    dirs.push_back(m.fullPath);
                }
                matched = true;
                break;
            }
        }
        if (!matched && fs::is_directory(id, ec)) {
            std::string normalized = id;
            while (normalized.size() > 1 && normalized.back() == '/') normalized.pop_back();
            if (std::find(dirs.begin(), dirs.end(), normalized) == dirs.end()) {
                dirs.push_back(normalized);
            }
        }
    }
    return dirs;
}

void ModManager::fetchCatalogAsync(CatalogCallback onDone) {
    struct Ctx {
        SoupSession* session;
        CatalogCallback cb;
    };

    SoupSession* session = soup_session_new();
    soup_session_set_user_agent(session, "BedrockGTK/1.8.9");
    SoupMessage* msg = soup_message_new("GET", kModDbUrl);
    auto* ctx = new Ctx{session, std::move(onDone)};

    soup_session_send_and_read_async(
        session, msg, G_PRIORITY_DEFAULT, nullptr,
        [](GObject* source, GAsyncResult* res, gpointer userData) {
            auto* c = static_cast<Ctx*>(userData);
            GError* err = nullptr;
            GBytes* bytes = soup_session_send_and_read_finish(SOUP_SESSION(source), res, &err);
            std::vector<RemoteMod> out;

            if (err || !bytes) {
                std::string emsg = err ? err->message : "Failed to fetch mod catalog.";
                if (err) g_error_free(err);
                if (c->cb) c->cb(false, {}, emsg);
                g_object_unref(c->session);
                delete c;
                return;
            }

            gsize len = 0;
            const char* data = static_cast<const char*>(g_bytes_get_data(bytes, &len));
            JsonParser* parser = json_parser_new();
            if (json_parser_load_from_data(parser, data, static_cast<gssize>(len), nullptr)) {
                JsonNode* root = json_parser_get_root(parser);
                if (root && JSON_NODE_HOLDS_ARRAY(root)) {
                    JsonArray* arr = json_node_get_array(root);
                    guint count = json_array_get_length(arr);
                    for (guint i = 0; i < count; ++i) {
                        JsonObject* mo = json_array_get_object_element(arr, i);
                        if (!mo) continue;
                        RemoteMod rm;
                        rm.name = getJsonStr(mo, "name");
                        rm.description = getJsonStr(mo, "description");
                        rm.imageUrl = getJsonStr(mo, "image");
                        rm.homepageUrl = getJsonStr(mo, "url");

                        if (json_object_has_member(mo, "versions")) {
                            JsonNode* vn = json_object_get_member(mo, "versions");
                            if (vn && JSON_NODE_HOLDS_ARRAY(vn)) {
                                JsonArray* varr = json_node_get_array(vn);
                                guint vcount = json_array_get_length(varr);
                                for (guint v = 0; v < vcount; ++v) {
                                    JsonObject* vo = json_array_get_object_element(varr, v);
                                    if (!vo) continue;
                                    RemoteModVersion rv;
                                    rv.version = getJsonStr(vo, "version");
                                    if (json_object_has_member(vo, "assets")) {
                                        JsonNode* an = json_object_get_member(vo, "assets");
                                        if (an && JSON_NODE_HOLDS_OBJECT(an)) {
                                            JsonObject* ao = json_node_get_object(an);
                                            GList* keys = json_object_get_members(ao);
                                            for (GList* l = keys; l != nullptr; l = l->next) {
                                                const char* k = static_cast<const char*>(l->data);
                                                std::string u = getJsonStr(ao, k);
                                                if (k && !u.empty()) rv.assets[k] = u;
                                            }
                                            g_list_free(keys);
                                        }
                                    }
                                    if (!rv.version.empty()) rm.versions.push_back(std::move(rv));
                                }
                            }
                        }
                        if (!rm.name.empty()) out.push_back(std::move(rm));
                    }
                }
            }

            g_object_unref(parser);
            g_bytes_unref(bytes);
            if (c->cb) c->cb(true, std::move(out), "");
            g_object_unref(c->session);
            delete c;
        },
        ctx);
    g_object_unref(msg);
}

void ModManager::downloadModAsync(const RemoteMod& mod,
                                  const RemoteModVersion& ver,
                                  const std::string& arch,
                                  ProgressCallback onProgress,
                                  CompletionCallback onDone) {
    auto it = ver.assets.find(arch);
    if (it == ver.assets.end() || it->second.empty()) {
        if (onDone) onDone(false, "No download asset available for architecture " + arch);
        return;
    }

    std::string url = it->second;
    fs::path cacheRoot = m_paths.cacheDir();
    fs::path targetDir = modFolderPath(mod.name, ver.version, arch);

    std::thread([this, mod, ver, arch, url, cacheRoot, targetDir,
                 onProgress = std::move(onProgress),
                 onDone = std::move(onDone)]() {
        fs::path tempFile = cacheRoot / ("mod-dl-" + sanitizeFilename(mod.name) + "-" + sanitizeFilename(ver.version));
        try {
            std::error_code ec;
            fs::create_directories(cacheRoot, ec);
            fs::create_directories(targetDir, ec);

            runOnMainLoop([onProgress, name = mod.name]() {
                if (onProgress) onProgress(0.05, "Downloading " + name + "…");
            });

            std::ofstream out(tempFile, std::ios::binary | std::ios::trunc);
            if (!out.is_open()) {
                throw std::runtime_error("Cannot open temporary file for mod download.");
            }

            CurlWriteCtx wctx;
            wctx.out = &out;
            wctx.onProgress = [onProgress, name = mod.name](double frac) {
                runOnMainLoop([onProgress, frac, name]() {
                    if (onProgress) onProgress(0.05 + 0.70 * frac, "Downloading " + name + "…");
                });
            };

            CURL* curl = curl_easy_init();
            if (!curl) throw std::runtime_error("Failed to initialize libcurl.");
            curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
            curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
            curl_easy_setopt(curl, CURLOPT_FAILONERROR, 1L);
            curl_easy_setopt(curl, CURLOPT_USERAGENT, "BedrockGTK/1.8.9");
            curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, curlWriteFn);
            curl_easy_setopt(curl, CURLOPT_WRITEDATA, &wctx);
            curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, curlProgressFn);
            curl_easy_setopt(curl, CURLOPT_XFERINFODATA, &wctx);
            curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);

            CURLcode res = curl_easy_perform(curl);
            curl_easy_cleanup(curl);
            out.close();

            if (res != CURLE_OK) {
                throw std::runtime_error(std::string("Download failed: ") + curl_easy_strerror(res));
            }

            runOnMainLoop([onProgress, name = mod.name]() {
                if (onProgress) onProgress(0.80, "Extracting " + name + "…");
            });

            if (isZipFile(tempFile)) {
                ZipExtractor extractor(tempFile.string());
                std::string dirPrefix = targetDir.string();
                if (!dirPrefix.empty() && dirPrefix.back() != '/') dirPrefix += '/';
                extractor.extractTo(
                    [&](const char* filename, std::string& outName) -> bool {
                        std::string fn(filename);
                        if (fn.empty() || fn.back() == '/' || fn.find("..") != std::string::npos) {
                            return false;
                        }
                        outName = dirPrefix + fn;
                        return true;
                    },
                    [onProgress, name = mod.name](size_t cur, size_t max,
                                                  ZipExtractor::FileHandle const&, size_t, size_t) {
                        if (!onProgress || max == 0) return;
                        double frac = 0.80 + 0.18 * (static_cast<double>(cur) / static_cast<double>(max));
                        runOnMainLoop([onProgress, frac, name]() {
                            if (onProgress) onProgress(frac, "Extracting " + name + "…");
                        });
                    });
            } else {
                std::string fname = fs::path(url).filename().string();
                if (fname.empty()) fname = mod.name + ".so";
                fs::copy_file(tempFile, targetDir / fname, fs::copy_options::overwrite_existing, ec);
            }

            // Write mod.json compatible with mcpelauncher-ui-qt
            JsonBuilder* b = json_builder_new();
            json_builder_begin_object(b);
            json_builder_set_member_name(b, "metadata");
            json_builder_begin_object(b);
            json_builder_set_member_name(b, "name");
            json_builder_add_string_value(b, mod.name.c_str());
            json_builder_set_member_name(b, "description");
            json_builder_add_string_value(b, mod.description.c_str());
            json_builder_set_member_name(b, "image");
            json_builder_add_string_value(b, mod.imageUrl.c_str());
            json_builder_set_member_name(b, "url");
            json_builder_add_string_value(b, mod.homepageUrl.c_str());
            json_builder_end_object(b);
            json_builder_set_member_name(b, "version");
            json_builder_begin_object(b);
            json_builder_set_member_name(b, "version");
            json_builder_add_string_value(b, ver.version.c_str());
            json_builder_end_object(b);
            json_builder_set_member_name(b, "arch");
            json_builder_add_string_value(b, arch.c_str());
            json_builder_end_object(b);

            JsonGenerator* gen = json_generator_new();
            json_generator_set_pretty(gen, TRUE);
            JsonNode* root = json_builder_get_root(b);
            json_generator_set_root(gen, root);
            json_generator_to_file(gen, (targetDir / "mod.json").c_str(), nullptr);
            json_node_free(root);
            g_object_unref(gen);
            g_object_unref(b);

            fs::remove(tempFile, ec);

            runOnMainLoop([this, onDone, name = mod.name, v = ver.version]() {
                scan();
                if (onDone) onDone(true, "Installed " + name + " (" + v + ")");
            });
        } catch (const std::exception& ex) {
            std::error_code ec;
            fs::remove(tempFile, ec);
            std::string err = ex.what();
            runOnMainLoop([onDone, err]() {
                if (onDone) onDone(false, err);
            });
        }
    }).detach();
}

void ModManager::fetchModIconAsync(const std::string& modName,
                                   const std::string& imageUrl,
                                   IconCallback onDone) {
    if (imageUrl.empty()) return;
    std::error_code ec;
    fs::path iconsDir = m_paths.cacheDir() / "mod-icons";
    fs::create_directories(iconsDir, ec);
    fs::path cacheFile = iconsDir / (sanitizeFilename(modName) + ".img");
    if (fs::exists(cacheFile, ec) && fs::file_size(cacheFile, ec) > 0) {
        if (onDone) onDone(cacheFile.string());
        return;
    }

    struct IconCtx {
        SoupSession* session;
        fs::path dest;
        IconCallback cb;
    };

    SoupSession* session = soup_session_new();
    soup_session_set_user_agent(session, "BedrockGTK/1.8.9");
    SoupMessage* msg = soup_message_new("GET", imageUrl.c_str());
    auto* ctx = new IconCtx{session, cacheFile, std::move(onDone)};

    soup_session_send_and_read_async(
        session, msg, G_PRIORITY_LOW, nullptr,
        [](GObject* source, GAsyncResult* res, gpointer userData) {
            auto* c = static_cast<IconCtx*>(userData);
            GError* err = nullptr;
            GBytes* bytes = soup_session_send_and_read_finish(SOUP_SESSION(source), res, &err);
            if (!err && bytes) {
                gsize sz = 0;
                const char* data = static_cast<const char*>(g_bytes_get_data(bytes, &sz));
                if (data && sz > 0) {
                    std::ofstream out(c->dest, std::ios::binary | std::ios::trunc);
                    out.write(data, static_cast<std::streamsize>(sz));
                    out.close();
                    if (out.good() && c->cb) {
                        c->cb(c->dest.string());
                    }
                }
                g_bytes_unref(bytes);
            }
            if (err) g_error_free(err);
            g_object_unref(c->session);
            delete c;
        },
        ctx);
    g_object_unref(msg);
}

} // namespace bedrock
