#include "core/HeroArtworkService.hpp"

#include <chrono>
#include <fstream>
#include <json-glib/json-glib.h>
#include <libsoup/soup.h>

namespace fs = std::filesystem;

namespace bedrock {

namespace {

constexpr const char* kMojangBaseUrl = "https://launchercontent.mojang.com";
constexpr const char* kMojangGamesUrl = "https://launchercontent.mojang.com/v2/games.json";
constexpr std::int64_t kCheckIntervalSeconds = 24 * 60 * 60; // 24 hours

std::int64_t nowUnixSeconds() {
    using namespace std::chrono;
    return duration_cast<seconds>(system_clock::now().time_since_epoch()).count();
}

std::string resolveUrl(const std::string& raw) {
    if (raw.empty()) return "";
    if (raw.rfind("http://", 0) == 0 || raw.rfind("https://", 0) == 0) return raw;
    if (raw[0] == '/') return std::string(kMojangBaseUrl) + raw;
    return std::string(kMojangBaseUrl) + "/" + raw;
}

} // namespace

HeroArtworkService::HeroArtworkService(const PathManager& paths) : m_paths(paths) {}

fs::path HeroArtworkService::artworkPath() const {
    return m_paths.cacheDir() / "hero-drop.img";
}

fs::path HeroArtworkService::metaPath() const {
    return m_paths.cacheDir() / "hero-drop.json";
}

std::string HeroArtworkService::cachedArtworkPath() const {
    std::error_code ec;
    auto p = artworkPath();
    if (fs::exists(p, ec) && fs::file_size(p, ec) > 0) {
        return p.string();
    }
    return "";
}

void HeroArtworkService::readMeta(std::string& outUrl, std::int64_t& outCheckedAt) const {
    outUrl.clear();
    outCheckedAt = 0;

    std::error_code ec;
    auto p = metaPath();
    if (!fs::exists(p, ec)) return;

    JsonParser* parser = json_parser_new();
    if (json_parser_load_from_file(parser, p.c_str(), nullptr)) {
        JsonNode* root = json_parser_get_root(parser);
        if (root && JSON_NODE_HOLDS_OBJECT(root)) {
            JsonObject* obj = json_node_get_object(root);
            if (json_object_has_member(obj, "url")) {
                if (const char* u = json_object_get_string_member(obj, "url")) {
                    outUrl = u;
                }
            }
            if (json_object_has_member(obj, "checkedAt")) {
                outCheckedAt = json_object_get_int_member(obj, "checkedAt");
            }
        }
    }
    g_object_unref(parser);
}

void HeroArtworkService::writeMeta(const std::string& url, std::int64_t checkedAt) const {
    m_paths.ensureDirectories();
    JsonBuilder* b = json_builder_new();
    json_builder_begin_object(b);
    json_builder_set_member_name(b, "url");
    json_builder_add_string_value(b, url.c_str());
    json_builder_set_member_name(b, "checkedAt");
    json_builder_add_int_value(b, checkedAt);
    json_builder_end_object(b);

    JsonGenerator* gen = json_generator_new();
    JsonNode* root = json_builder_get_root(b);
    json_generator_set_root(gen, root);
    json_generator_to_file(gen, metaPath().c_str(), nullptr);

    json_node_free(root);
    g_object_unref(gen);
    g_object_unref(b);
}

std::string HeroArtworkService::parseBedrockHeroUrl(const std::string& jsonText) {
    if (jsonText.empty()) return "";

    JsonParser* parser = json_parser_new();
    std::string bedrockUrl;
    std::string javaFallbackUrl;

    if (json_parser_load_from_data(parser, jsonText.data(),
                                   static_cast<gssize>(jsonText.size()), nullptr)) {
        JsonNode* root = json_parser_get_root(parser);
        if (root && JSON_NODE_HOLDS_OBJECT(root)) {
            JsonObject* rootObj = json_node_get_object(root);
            if (json_object_has_member(rootObj, "entries")) {
                JsonArray* entries = json_object_get_array_member(rootObj, "entries");
                guint len = json_array_get_length(entries);
                for (guint i = 0; i < len; ++i) {
                    JsonObject* entry = json_array_get_object_element(entries, i);
                    if (!entry || !json_object_has_member(entry, "productId") ||
                        !json_object_has_member(entry, "heroImage")) {
                        continue;
                    }
                    const char* pid = json_object_get_string_member(entry, "productId");
                    JsonObject* hero = json_object_get_object_member(entry, "heroImage");
                    if (!pid || !hero || !json_object_has_member(hero, "url")) continue;
                    const char* url = json_object_get_string_member(hero, "url");
                    if (!url || !*url) continue;

                    std::string pidStr(pid);
                    if (pidStr == "bedrock") {
                        bedrockUrl = resolveUrl(url);
                        break;
                    } else if (pidStr == "java" && javaFallbackUrl.empty()) {
                        javaFallbackUrl = resolveUrl(url);
                    }
                }
            }
        }
    }

    g_object_unref(parser);
    return !bedrockUrl.empty() ? bedrockUrl : javaFallbackUrl;
}

void HeroArtworkService::checkForUpdateAsync(bool force, UpdateCallback onDone) {
    std::string cachedUrl;
    std::int64_t checkedAt = 0;
    readMeta(cachedUrl, checkedAt);

    std::string existingImg = cachedArtworkPath();
    std::int64_t now = nowUnixSeconds();

    if (!force && !cachedUrl.empty() && !existingImg.empty() &&
        (now - checkedAt) < kCheckIntervalSeconds) {
        if (onDone) onDone(false, existingImg);
        return;
    }

    struct Ctx {
        HeroArtworkService* self;
        SoupSession* session;
        std::string cachedUrl;
        std::string existingImg;
        UpdateCallback cb;
    };

    SoupSession* session = soup_session_new();
    soup_session_set_user_agent(session, "BedrockGTK/1.8.9");
    SoupMessage* msg = soup_message_new("GET", kMojangGamesUrl);
    auto* ctx = new Ctx{this, session, std::move(cachedUrl), std::move(existingImg), std::move(onDone)};

    soup_session_send_and_read_async(
        session, msg, G_PRIORITY_LOW, nullptr,
        [](GObject* source, GAsyncResult* res, gpointer userData) {
            auto* c = static_cast<Ctx*>(userData);
            GError* err = nullptr;
            GBytes* bytes = soup_session_send_and_read_finish(SOUP_SESSION(source), res, &err);
            if (err || !bytes) {
                if (err) g_error_free(err);
                if (c->cb) c->cb(false, c->existingImg);
                g_object_unref(c->session);
                delete c;
                return;
            }

            gsize len = 0;
            const char* data = static_cast<const char*>(g_bytes_get_data(bytes, &len));
            std::string heroUrl = parseBedrockHeroUrl(std::string(data, len));
            g_bytes_unref(bytes);

            if (heroUrl.empty()) {
                if (c->cb) c->cb(false, c->existingImg);
                g_object_unref(c->session);
                delete c;
                return;
            }

            // Same drop artwork as cached: just refresh checkedAt timestamp, skip image download!
            if (heroUrl == c->cachedUrl && !c->existingImg.empty()) {
                c->self->writeMeta(heroUrl, nowUnixSeconds());
                if (c->cb) c->cb(false, c->existingImg);
                g_object_unref(c->session);
                delete c;
                return;
            }

            // New drop detected — download the new hero image once
            struct ImgCtx {
                HeroArtworkService* self;
                SoupSession* session;
                std::string heroUrl;
                UpdateCallback cb;
            };
            auto* ic = new ImgCtx{c->self, c->session, heroUrl, std::move(c->cb)};
            delete c;

            SoupMessage* imgMsg = soup_message_new("GET", ic->heroUrl.c_str());
            soup_session_send_and_read_async(
                ic->session, imgMsg, G_PRIORITY_LOW, nullptr,
                [](GObject* src, GAsyncResult* imgRes, gpointer data) {
                    auto* imgCtx = static_cast<ImgCtx*>(data);
                    GError* ierr = nullptr;
                    GBytes* ibytes = soup_session_send_and_read_finish(SOUP_SESSION(src), imgRes, &ierr);
                    if (ierr || !ibytes) {
                        if (ierr) g_error_free(ierr);
                        if (imgCtx->cb) imgCtx->cb(false, "");
                        g_object_unref(imgCtx->session);
                        delete imgCtx;
                        return;
                    }

                    gsize ilen = 0;
                    const char* idata = static_cast<const char*>(g_bytes_get_data(ibytes, &ilen));
                    bool saved = false;
                    std::string finalPath;
                    if (idata && ilen > 1024) {
                        imgCtx->self->m_paths.ensureDirectories();
                        fs::path dest = imgCtx->self->artworkPath();
                        fs::path tmp = dest;
                        tmp += ".tmp";
                        std::ofstream out(tmp, std::ios::binary);
                        if (out.is_open()) {
                            out.write(idata, static_cast<std::streamsize>(ilen));
                            out.close();
                            std::error_code ec;
                            fs::rename(tmp, dest, ec);
                            if (!ec) {
                                imgCtx->self->writeMeta(imgCtx->heroUrl, nowUnixSeconds());
                                finalPath = dest.string();
                                saved = true;
                            }
                        }
                    }
                    g_bytes_unref(ibytes);

                    if (imgCtx->cb) imgCtx->cb(saved, finalPath);
                    g_object_unref(imgCtx->session);
                    delete imgCtx;
                },
                ic);
            g_object_unref(imgMsg);
        },
        ctx);
    g_object_unref(msg);
}

} // namespace bedrock
