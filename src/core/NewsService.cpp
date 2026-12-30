#include "core/NewsService.hpp"

#include <fstream>
#include <iomanip>
#include <json-glib/json-glib.h>
#include <libsoup/soup.h>
#include <sstream>

namespace fs = std::filesystem;

namespace bedrock {

namespace {

std::string resolveMinecraftNetUrl(const std::string& raw) {
    if (raw.empty()) return "";
    if (raw.rfind("http://", 0) == 0 || raw.rfind("https://", 0) == 0) return raw;
    if (raw[0] == '/') return "https://www.minecraft.net" + raw;
    return "https://www.minecraft.net/" + raw;
}

std::string hashUrlHex(const std::string& url) {
    std::size_t h = std::hash<std::string>{}(url);
    std::ostringstream oss;
    oss << std::hex << std::setfill('0') << std::setw(16) << h;
    return oss.str();
}

} // namespace

void NewsService::fetchPageAsync(int page, Callback onDone) {
    std::string url =
        "https://www.minecraft.net/content/minecraftnet/language-masters/en-us/"
        "jcr:content/root/container/image_grid_a_copy_64.articles.page-" +
        std::to_string(page) + ".json";

    struct Ctx {
        SoupSession* session;
        Callback cb;
    };

    SoupSession* session = soup_session_new();
    soup_session_set_user_agent(session, "BedrockGTK/1.8.9");
    SoupMessage* msg = soup_message_new("GET", url.c_str());
    auto* ctx = new Ctx{session, std::move(onDone)};

    soup_session_send_and_read_async(
        session, msg, G_PRIORITY_DEFAULT, nullptr,
        [](GObject* source, GAsyncResult* res, gpointer userData) {
            auto* c = static_cast<Ctx*>(userData);
            GError* err = nullptr;
            GBytes* bytes = soup_session_send_and_read_finish(SOUP_SESSION(source), res, &err);
            std::vector<NewsArticle> out;

            if (err || !bytes) {
                std::string emsg = err ? err->message : "Unable to load news feed.";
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
                if (root && JSON_NODE_HOLDS_OBJECT(root)) {
                    JsonObject* rootObj = json_node_get_object(root);
                    if (json_object_has_member(rootObj, "article_grid")) {
                        JsonArray* grid = json_object_get_array_member(rootObj, "article_grid");
                        guint count = json_array_get_length(grid);
                        for (guint i = 0; i < count; ++i) {
                            JsonObject* item = json_array_get_object_element(grid, i);
                            if (!item) continue;
                            JsonObject* tile = nullptr;
                            if (json_object_has_member(item, "preferred_tile")) {
                                tile = json_object_get_object_member(item, "preferred_tile");
                            }
                            if (!tile && json_object_has_member(item, "default_tile")) {
                                tile = json_object_get_object_member(item, "default_tile");
                            }
                            if (!tile) continue;

                            NewsArticle art;
                            if (json_object_has_member(tile, "title")) {
                                const char* t = json_object_get_string_member(tile, "title");
                                if (t) art.title = t;
                            }
                            if (art.title.empty() && json_object_has_member(tile, "text")) {
                                const char* t = json_object_get_string_member(tile, "text");
                                if (t) art.title = t;
                            }
                            if (json_object_has_member(tile, "sub_header")) {
                                const char* s = json_object_get_string_member(tile, "sub_header");
                                if (s) art.summary = s;
                            }
                            if (json_object_has_member(item, "article_url")) {
                                const char* u = json_object_get_string_member(item, "article_url");
                                if (u) art.url = resolveMinecraftNetUrl(u);
                            }
                            if (json_object_has_member(item, "primary_category")) {
                                const char* cat = json_object_get_string_member(item, "primary_category");
                                if (cat) art.category = cat;
                            }
                            if (json_object_has_member(tile, "image")) {
                                JsonObject* img = json_object_get_object_member(tile, "image");
                                if (img && json_object_has_member(img, "imageURL")) {
                                    const char* iu = json_object_get_string_member(img, "imageURL");
                                    if (iu) art.imageUrl = resolveMinecraftNetUrl(iu);
                                }
                            }
                            if (!art.title.empty()) out.push_back(std::move(art));
                        }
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

void NewsService::fetchImageAsync(const std::string& url,
                                  const fs::path& cacheDir,
                                  ImageCallback onDone) {
    if (url.empty()) {
        if (onDone) onDone(false, "");
        return;
    }

    fs::path imgDir = cacheDir / "news-images";
    fs::path cachedPath = imgDir / (hashUrlHex(url) + ".img");
    std::error_code ec;
    if (fs::exists(cachedPath, ec) && fs::file_size(cachedPath, ec) > 0) {
        if (onDone) onDone(true, cachedPath.string());
        return;
    }

    struct ImgCtx {
        SoupSession* session;
        fs::path imgDir;
        fs::path cachedPath;
        ImageCallback cb;
    };

    SoupSession* session = soup_session_new();
    soup_session_set_user_agent(session, "BedrockGTK/1.8.9");
    SoupMessage* msg = soup_message_new("GET", url.c_str());
    auto* ctx = new ImgCtx{session, std::move(imgDir), std::move(cachedPath), std::move(onDone)};

    soup_session_send_and_read_async(
        session, msg, G_PRIORITY_LOW, nullptr,
        [](GObject* source, GAsyncResult* res, gpointer userData) {
            auto* c = static_cast<ImgCtx*>(userData);
            GError* err = nullptr;
            GBytes* bytes = soup_session_send_and_read_finish(SOUP_SESSION(source), res, &err);
            if (err || !bytes) {
                if (err) g_error_free(err);
                if (c->cb) c->cb(false, "");
                g_object_unref(c->session);
                delete c;
                return;
            }

            gsize len = 0;
            const char* data = static_cast<const char*>(g_bytes_get_data(bytes, &len));
            bool ok = false;
            if (data && len > 256) {
                std::error_code fec;
                fs::create_directories(c->imgDir, fec);
                fs::path tmp = c->cachedPath;
                tmp += ".tmp";
                std::ofstream out(tmp, std::ios::binary);
                if (out.is_open()) {
                    out.write(data, static_cast<std::streamsize>(len));
                    out.close();
                    fs::rename(tmp, c->cachedPath, fec);
                    ok = !fec;
                }
            }
            g_bytes_unref(bytes);

            if (c->cb) c->cb(ok, ok ? c->cachedPath.string() : "");
            g_object_unref(c->session);
            delete c;
        },
        ctx);
    g_object_unref(msg);
}

} // namespace bedrock
