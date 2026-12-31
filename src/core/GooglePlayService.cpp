#include "core/GooglePlayService.hpp"

#include <curl/curl.h>
#include <filesystem>
#include <fstream>
#include <glib.h>
#include <json-glib/json-glib.h>
#include <thread>
#include <zlib.h>

namespace fs = std::filesystem;

namespace bedrock {

namespace {

constexpr const char* kMinecraftPackage = "com.mojang.minecraftpe";
constexpr const char* kMinecraftTrialPackage = "com.mojang.minecrafttrialpe";

struct IdleFn {
    std::function<void()> fn;
};

void postToMainLoop(std::function<void()> fn) {
    auto* p = new IdleFn{std::move(fn)};
    g_idle_add([](gpointer data) -> gboolean {
        auto* f = static_cast<IdleFn*>(data);
        if (f->fn) f->fn();
        delete f;
        return G_SOURCE_REMOVE;
    }, p);
}

struct CurlDownloadCtx {
    std::ofstream* file = nullptr;
    z_stream zs{};
    bool gzip = false;
    bool zsInit = false;
    std::atomic<bool>* cancelFlag = nullptr;
    std::function<void(double)> onProgress;
};

size_t writeCallback(char* ptr, size_t size, size_t nmemb, void* userdata) {
    auto* ctx = static_cast<CurlDownloadCtx*>(userdata);
    if (ctx->cancelFlag && ctx->cancelFlag->load()) {
        return 0;
    }
    size_t total = size * nmemb;
    if (!ctx->gzip) {
        ctx->file->write(ptr, static_cast<std::streamsize>(total));
        return ctx->file->good() ? total : 0;
    }

    char outBuf[16384];
    ctx->zs.avail_in = static_cast<uInt>(total);
    ctx->zs.next_in = reinterpret_cast<Bytef*>(ptr);
    while (ctx->zs.avail_in > 0) {
        ctx->zs.avail_out = sizeof(outBuf);
        ctx->zs.next_out = reinterpret_cast<Bytef*>(outBuf);
        int ret = inflate(&ctx->zs, Z_NO_FLUSH);
        if (ret != Z_OK && ret != Z_STREAM_END) {
            return 0;
        }
        size_t have = sizeof(outBuf) - ctx->zs.avail_out;
        if (have > 0) {
            ctx->file->write(outBuf, static_cast<std::streamsize>(have));
            if (!ctx->file->good()) return 0;
        }
        if (ret == Z_STREAM_END) break;
    }
    return total;
}

int progressCallback(void* clientp, curl_off_t dltotal, curl_off_t dlnow, curl_off_t, curl_off_t) {
    auto* ctx = static_cast<CurlDownloadCtx*>(clientp);
    if (ctx->cancelFlag && ctx->cancelFlag->load()) return 1;
    if (ctx->onProgress && dltotal > 0) {
        ctx->onProgress(static_cast<double>(dlnow) / static_cast<double>(dltotal));
    }
    return 0;
}

bool downloadApkFile(const std::string& url,
                     const std::string& cookieHeader,
                     bool gzipped,
                     const fs::path& destPath,
                     std::atomic<bool>& cancelFlag,
                     std::function<void(double)> onProgress,
                     std::string& outError) {
    std::ofstream out(destPath, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) {
        outError = "Cannot open file for writing: " + destPath.string();
        return false;
    }

    CurlDownloadCtx ctx;
    ctx.file = &out;
    ctx.gzip = gzipped;
    ctx.cancelFlag = &cancelFlag;
    ctx.onProgress = std::move(onProgress);

    if (gzipped) {
        ctx.zs.zalloc = Z_NULL;
        ctx.zs.zfree = Z_NULL;
        ctx.zs.opaque = Z_NULL;
        if (inflateInit2(&ctx.zs, 16 + MAX_WBITS) != Z_OK) {
            outError = "Failed to initialize zlib inflate.";
            return false;
        }
        ctx.zsInit = true;
    }

    CURL* curl = curl_easy_init();
    if (!curl) {
        if (ctx.zsInit) inflateEnd(&ctx.zs);
        outError = "Failed to initialize libcurl.";
        return false;
    }

    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_FAILONERROR, 1L);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, writeCallback);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &ctx);
    curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, progressCallback);
    curl_easy_setopt(curl, CURLOPT_XFERINFODATA, &ctx);
    curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
    if (!cookieHeader.empty()) {
        curl_easy_setopt(curl, CURLOPT_COOKIE, cookieHeader.c_str());
    }

    CURLcode res = curl_easy_perform(curl);
    curl_easy_cleanup(curl);
    if (ctx.zsInit) inflateEnd(&ctx.zs);
    out.close();

    if (cancelFlag.load()) {
        outError = "Download cancelled.";
        return false;
    }
    if (res != CURLE_OK) {
        outError = std::string("Download failed: ") + curl_easy_strerror(res);
        return false;
    }
    return true;
}

} // namespace

GooglePlayService::GooglePlayService(const PathManager& paths, VersionManager& versionManager)
    : m_paths(paths), m_versionManager(versionManager) {
    m_paths.ensureDirectories();
    initDeviceInfo();
    m_loginCache = std::make_unique<playapi::file_login_cache>(m_paths.playTokenCachePath().string());
    m_loginApi = std::make_unique<playapi::login_api>(m_device, *m_loginCache);
    m_playApi = std::make_unique<playapi::api>(m_device);
    loadSavedAccount();
}

GooglePlayService::~GooglePlayService() {
    cancelDownload();
}

void GooglePlayService::initDeviceInfo() {
    m_device = playapi::device_info{};
    if (m_chromeOSMode || m_trialMode) {
        const char* features[] = {
            "android.hardware.faketouch", "android.software.backup",
            "org.chromium.arc.device_management", "android.software.print",
            "android.software.activities_on_secondary_displays",
            "com.google.android.feature.PIXEL_2017_EXPERIENCE",
            "android.software.voice_recognizers", "android.software.picture_in_picture",
            "android.software.cant_save_state",
            "com.google.android.feature.PIXEL_2018_EXPERIENCE",
            "android.hardware.opengles.aep", "android.hardware.type.pc",
            "android.hardware.bluetooth", "com.google.android.feature.GOOGLE_BUILD",
            "org.chromium.arc", "android.hardware.audio.output",
            "android.software.verified_boot", "android.hardware.camera.front",
            "android.hardware.screen.portrait", "com.google.android.feature.TURBO_PRELOAD",
            "android.hardware.microphone", "android.software.autofill",
            "com.google.android.feature.PIXEL_EXPERIENCE", "android.hardware.bluetooth_le",
            "android.software.input_methods", "android.software.companion_device_setup",
            "com.google.android.feature.WELLBEING", "android.hardware.wifi.passpoint",
            "android.hardware.screen.landscape", "android.hardware.ram.normal",
            "android.software.webview", "android.hardware.camera.any",
            "android.hardware.location.network", "android.software.cts",
            "android.apps.dialer.SUPPORTED", "com.google.android.feature.GOOGLE_EXPERIENCE",
            "com.google.android.feature.EXCHANGE_6_2",
            "android.software.freeform_window_management", "android.software.midi",
            "android.hardware.wifi", "android.hardware.location",
            "org.chromium.arc.video.encode_dynamic_bitrate"
        };
        m_device.config_system_features.clear();
        for (const char* f : features) {
            m_device.config_system_features.push_back({f, 0});
        }
        const char* sharedlibs[] = {
            "android.test.base", "android.test.mock", "com.google.android.chromeos",
            "com.google.android.media.effects", "org.chromium.arc.bridge", "org.chromium.arc",
            "com.android.location.provider", "android.ext.shared", "javax.obex",
            "com.google.android.gms", "android.ext.services", "android.test.runner",
            "org.chromium.arc.mojom", "com.google.android.dialer.support",
            "com.google.android.maps", "org.apache.http.legacy",
            "com.android.media.remotedisplay", "android.mediadrm.signer"
        };
        m_device.config_system_shared_libraries.clear();
        for (const char* lib : sharedlibs) {
            m_device.config_system_shared_libraries.push_back(lib);
        }
    }
    m_device.config_native_platforms = m_paths.supportedAbis();
    m_device.build_sdk_version = 36;
    m_device.generate_fields();
}

void GooglePlayService::setMode(bool chromeOSMode, bool trialMode, bool keepApks) {
    std::lock_guard<std::mutex> lock(m_mutex);
    bool effectiveChromeOS = chromeOSMode || trialMode;
    bool prevChromeOS = m_chromeOSMode || m_trialMode;
    m_chromeOSMode = chromeOSMode;
    m_trialMode = trialMode;
    m_keepApks = keepApks;

    if (effectiveChromeOS != prevChromeOS) {
        initDeviceInfo();
        m_checkin = playapi::checkin_result{};
        m_apiInitialized = false;
        m_playApi = std::make_unique<playapi::api>(m_device);
    }
}

void GooglePlayService::refreshCheckinAsync(std::function<void(bool ok, const std::string& message)> onDone) {
    std::thread([this, onDone = std::move(onDone)]() {
        try {
            std::lock_guard<std::mutex> lock(m_mutex);
            if (!m_account.signedIn) {
                throw std::runtime_error("Not signed in to Google Play.");
            }
            initDeviceInfo();
            m_checkin = playapi::checkin_result{};
            m_apiInitialized = false;
            m_playApi = std::make_unique<playapi::api>(m_device);
            m_loginApi->set_token(m_account.email, m_account.token);
            ensureApiReadyLocked();
            postToMainLoop([onDone]() {
                if (onDone) onDone(true, "Google Play checkin refreshed.");
            });
        } catch (const std::exception& ex) {
            std::string err = ex.what();
            postToMainLoop([onDone, err]() {
                if (onDone) onDone(false, "Checkin refresh failed: " + err);
            });
        }
    }).detach();
}

void GooglePlayService::loadSavedAccount() {
    std::error_code ec;
    auto path = m_paths.playAccountPath();
    if (!fs::exists(path, ec)) return;

    JsonParser* parser = json_parser_new();
    if (json_parser_load_from_file(parser, path.c_str(), nullptr)) {
        JsonNode* root = json_parser_get_root(parser);
        if (root && JSON_NODE_HOLDS_OBJECT(root)) {
            JsonObject* obj = json_node_get_object(root);
            auto getStr = [&](const char* k) -> std::string {
                if (!json_object_has_member(obj, k)) return "";
                const char* v = json_object_get_string_member(obj, k);
                return v ? v : "";
            };
            m_account.email = getStr("email");
            m_account.userId = getStr("userId");
            m_account.token = getStr("token");
            m_account.signedIn = !m_account.email.empty() && !m_account.token.empty();
            if (m_account.signedIn) {
                m_loginApi->set_token(m_account.email, m_account.token);
            }
            if (json_object_has_member(obj, "androidId")) {
                m_checkin.android_id = static_cast<unsigned long long>(json_object_get_int_member(obj, "androidId"));
            }
            if (json_object_has_member(obj, "securityToken")) {
                m_checkin.security_token = static_cast<unsigned long long>(json_object_get_int_member(obj, "securityToken"));
            }
            m_checkin.device_data_version_info = getStr("deviceDataVersionInfo");
            m_playApi->device_config_token = getStr("deviceConfigToken");
            m_playApi->toc_cookie = getStr("tocCookie");
        }
    }
    g_object_unref(parser);
}

void GooglePlayService::saveAccount() const {
    m_paths.ensureDirectories();
    JsonBuilder* b = json_builder_new();
    json_builder_begin_object(b);
    json_builder_set_member_name(b, "email");
    json_builder_add_string_value(b, m_account.email.c_str());
    json_builder_set_member_name(b, "userId");
    json_builder_add_string_value(b, m_account.userId.c_str());
    json_builder_set_member_name(b, "token");
    json_builder_add_string_value(b, m_account.token.c_str());
    json_builder_set_member_name(b, "androidId");
    json_builder_add_int_value(b, static_cast<gint64>(m_checkin.android_id));
    json_builder_set_member_name(b, "securityToken");
    json_builder_add_int_value(b, static_cast<gint64>(m_checkin.security_token));
    json_builder_set_member_name(b, "deviceDataVersionInfo");
    json_builder_add_string_value(b, m_checkin.device_data_version_info.c_str());
    json_builder_set_member_name(b, "deviceConfigToken");
    json_builder_add_string_value(b, m_playApi->device_config_token.c_str());
    json_builder_set_member_name(b, "tocCookie");
    json_builder_add_string_value(b, m_playApi->toc_cookie.c_str());
    json_builder_end_object(b);

    JsonGenerator* gen = json_generator_new();
    json_generator_set_pretty(gen, TRUE);
    JsonNode* root = json_builder_get_root(b);
    json_generator_set_root(gen, root);
    json_generator_to_file(gen, m_paths.playAccountPath().c_str(), nullptr);
    json_node_free(root);
    g_object_unref(gen);
    g_object_unref(b);
}

void GooglePlayService::ensureApiReadyLocked() {
    if (!m_account.signedIn) {
        throw std::runtime_error("Not signed in to Google Play.");
    }
    if (m_apiInitialized) return;

    if (m_checkin.android_id == 0) {
        playapi::checkin_api checkin(m_device);
        checkin.add_auth(*m_loginApi)->call();
        m_checkin = checkin.perform_checkin()->call();
    }
    m_playApi->set_checkin_data(m_checkin);
    m_playApi->set_auth(*m_loginApi)->call();

    if (m_playApi->toc_cookie.empty() || m_playApi->device_config_token.empty()) {
        m_playApi->fetch_user_settings()->call();
        auto toc = m_playApi->fetch_toc()->call();
        if (toc.payload().tocresponse().has_cookie()) {
            m_playApi->set_toc_cookie(toc.payload().tocresponse().cookie());
        }
        if (toc.payload().tocresponse().requiresuploaddeviceconfig()) {
            auto resp = m_playApi->upload_device_config()->call();
            if (resp.payload().has_uploaddeviceconfigresponse()) {
                m_playApi->set_device_config_token(
                    resp.payload().uploaddeviceconfigresponse().uploaddeviceconfigtoken());
            }
        }
        if (toc.payload().tocresponse().has_toscontent()) {
            m_playApi->accept_tos(toc.payload().tocresponse().tostoken(), false)->call();
        }
    }
    saveAccount();
    m_apiInitialized = true;
}

void GooglePlayService::signInWithOAuthTokenAsync(const std::string& oauthToken,
                                                  const std::string& email,
                                                  const std::string& userId,
                                                  AuthCallback onDone) {
    std::thread([this, oauthToken, email, userId, onDone = std::move(onDone)]() {
        try {
            std::lock_guard<std::mutex> lock(m_mutex);
            m_loginCache->clear();
            m_apiInitialized = false;
            m_loginApi->perform_with_access_token(oauthToken, email, true)->call();

            m_account.email = m_loginApi->get_email().empty() ? email : m_loginApi->get_email();
            m_account.token = m_loginApi->get_token();
            m_account.userId = userId;
            m_account.signedIn = !m_account.token.empty();
            if (!m_account.signedIn) {
                throw std::runtime_error("Google Play did not return a valid session token.");
            }
            ensureApiReadyLocked();
            auto accCopy = m_account;
            postToMainLoop([onDone, accCopy]() {
                if (onDone) onDone(true, accCopy, "");
            });
        } catch (const std::exception& ex) {
            std::string err = ex.what();
            auto accCopy = m_account;
            postToMainLoop([onDone, accCopy, err]() {
                if (onDone) onDone(false, accCopy, err);
            });
        }
    }).detach();
}

void GooglePlayService::signOut() {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_account = GoogleAccountInfo{};
    m_checkin = playapi::checkin_result{};
    m_apiInitialized = false;
    m_loginCache->clear();
    m_playApi = std::make_unique<playapi::api>(m_device);
    m_loginApi = std::make_unique<playapi::login_api>(m_device, *m_loginCache);
    std::error_code ec;
    fs::remove(m_paths.playAccountPath(), ec);
}

void GooglePlayService::queryLatestMinecraftAsync(LatestVersionCallback onDone) {
    std::thread([this, onDone = std::move(onDone)]() {
        try {
            std::lock_guard<std::mutex> lock(m_mutex);
            ensureApiReadyLocked();
            const char* pkg = m_trialMode ? kMinecraftTrialPackage : kMinecraftPackage;
            auto resp = m_playApi->details(pkg)->call();
            auto app = resp.payload().detailsresponse().docv2().details().appdetails();
            PlayLatestVersionInfo info;
            info.versionString = app.versionstring();
            info.versionCode = app.versioncode();
            info.isBeta = app.testingprograminfo().subscribed() || app.testingprograminfo().subscribed1();
            postToMainLoop([onDone, info]() {
                if (onDone) onDone(true, info, "");
            });
        } catch (const std::exception& ex) {
            std::string err = ex.what();
            postToMainLoop([onDone, err]() {
                if (onDone) onDone(false, PlayLatestVersionInfo{}, err);
            });
        }
    }).detach();
}

void GooglePlayService::downloadVersionAsync(int versionCode,
                                             const std::string& versionLabel,
                                             ProgressCallback onProgress,
                                             DownloadCallback onDone) {
    if (m_downloading.exchange(true)) {
        if (onDone) onDone(false, "Another download is already in progress.");
        return;
    }
    m_cancelRequested.store(false);

    std::thread([this, versionCode, versionLabel,
                 onProgress = std::move(onProgress),
                 onDone = std::move(onDone)]() {
        std::vector<std::string> downloadedApks;
        try {
            {
                std::lock_guard<std::mutex> lock(m_mutex);
                ensureApiReadyLocked();
            }

            postToMainLoop([onProgress, versionLabel]() {
                if (onProgress) onProgress(0.05, "Requesting download links for " + versionLabel + "...");
            });

            playapi::proto::finsky::response::ResponseWrapper resp;
            bool keepApksLocal = false;
            int deliveryCode = versionCode;
            {
                std::lock_guard<std::mutex> lock(m_mutex);
                ensureApiReadyLocked();
                keepApksLocal = m_keepApks;
                if ((m_chromeOSMode || m_trialMode) &&
                    ((versionCode > 982000000 && versionCode < 990000000) ||
                     (versionCode > 972000000 && versionCode < 980000000))) {
                    deliveryCode = versionCode + 1000000000;
                }
                const char* pkg = m_trialMode ? kMinecraftTrialPackage : kMinecraftPackage;
                resp = m_playApi->delivery(pkg, deliveryCode, std::string())->call();
            }

            auto dd = resp.payload().deliveryresponse().appdeliverydata();
            std::string mainUrl = dd.has_gzippeddownloadurl() ? dd.gzippeddownloadurl() : dd.downloadurl();
            if (mainUrl.empty()) {
                throw std::runtime_error(
                    "Google Play did not provide a download URL for version " + versionLabel +
                    " (verify you own Minecraft on this account, or sign up for Beta for beta builds).");
            }

            std::string cookieHeader;
            for (int i = 0; i < dd.downloadauthcookie_size(); ++i) {
                if (i > 0) cookieHeader += "; ";
                cookieHeader += dd.downloadauthcookie(i).name() + "=" + dd.downloadauthcookie(i).value();
            }

            m_paths.ensureDirectories();
            fs::path dlDir = m_paths.apksDir() / ("dl-" + std::to_string(versionCode));
            std::error_code ec;
            fs::create_directories(dlDir, ec);

            struct Part {
                std::string name;
                std::string url;
                bool gzip;
            };
            std::vector<Part> parts;
            parts.push_back({"base.apk", mainUrl, dd.has_gzippeddownloadurl()});
            for (int i = 0; i < dd.splitdeliverydata_size(); ++i) {
                const auto& sp = dd.splitdeliverydata(i);
                std::string surl = sp.has_gzippeddownloadurl() ? sp.gzippeddownloadurl() : sp.downloadurl();
                if (!surl.empty()) {
                    std::string splitName = sp.id().empty() ? ("split-" + std::to_string(i)) : sp.id();
                    parts.push_back({splitName + ".apk", surl, sp.has_gzippeddownloadurl()});
                }
            }

            for (std::size_t i = 0; i < parts.size(); ++i) {
                fs::path dest = dlDir / parts[i].name;
                std::string dlErr;
                std::string label = "Downloading " + parts[i].name + " (" +
                                    std::to_string(i + 1) + "/" + std::to_string(parts.size()) + ")...";
                bool ok = downloadApkFile(
                    parts[i].url, cookieHeader, parts[i].gzip, dest, m_cancelRequested,
                    [onProgress, i, total = parts.size(), label](double frac) {
                        double overall = 0.08 + 0.67 * ((static_cast<double>(i) + frac) / static_cast<double>(total));
                        postToMainLoop([onProgress, overall, label]() {
                            if (onProgress) onProgress(overall, label);
                        });
                    },
                    dlErr);
                if (!ok) {
                    throw std::runtime_error(dlErr);
                }
                downloadedApks.push_back(dest.string());
            }

            m_versionManager.importApksAsync(
                downloadedApks,
                [onProgress](double frac, const std::string& st) {
                    if (onProgress) onProgress(0.75 + 0.25 * frac, st);
                },
                [this, onDone, dlDir, keepApksLocal](bool ok, const std::string& msg) {
                    if (!keepApksLocal) {
                        std::error_code remEc;
                        fs::remove_all(dlDir, remEc);
                    }
                    m_downloading.store(false);
                    if (onDone) onDone(ok, msg);
                },
                deliveryCode);
        } catch (const std::exception& ex) {
            std::string err = ex.what();
            m_downloading.store(false);
            postToMainLoop([onDone, err]() {
                if (onDone) onDone(false, err);
            });
        }
    }).detach();
}

void GooglePlayService::cancelDownload() {
    m_cancelRequested.store(true);
}

} // namespace bedrock
