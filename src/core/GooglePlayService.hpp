#pragma once

#include "core/PathManager.hpp"
#include "core/VersionManager.hpp"
#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <playapi/api.h>
#include <playapi/checkin.h>
#include <playapi/device_info.h>
#include <playapi/file_login_cache.h>
#include <playapi/login.h>
#include <string>

namespace bedrock {

struct GoogleAccountInfo {
    std::string email;
    std::string userId;
    std::string token;
    bool signedIn = false;
};

struct PlayLatestVersionInfo {
    std::string versionString;
    int versionCode = 0;
    bool isBeta = false;
};

class GooglePlayService {
public:
    using AuthCallback = std::function<void(bool success, const GoogleAccountInfo& account, const std::string& error)>;
    using LatestVersionCallback = std::function<void(bool success, const PlayLatestVersionInfo& info, const std::string& error)>;
    using ProgressCallback = std::function<void(double fraction, const std::string& status)>;
    using DownloadCallback = std::function<void(bool success, const std::string& message)>;

    GooglePlayService(const PathManager& paths, VersionManager& versionManager);
    ~GooglePlayService();

    const GoogleAccountInfo& account() const { return m_account; }
    bool isSignedIn() const { return m_account.signedIn; }
    bool isDownloading() const { return m_downloading.load(); }

    void setMode(bool chromeOSMode, bool trialMode, bool keepApks);
    void refreshCheckinAsync(std::function<void(bool ok, const std::string& message)> onDone);

    void signInWithOAuthTokenAsync(const std::string& oauthToken,
                                   const std::string& email,
                                   const std::string& userId,
                                   AuthCallback onDone);
    void signOut();

    void queryLatestMinecraftAsync(LatestVersionCallback onDone);
    void downloadVersionAsync(int versionCode,
                              const std::string& versionLabel,
                              ProgressCallback onProgress,
                              DownloadCallback onDone);
    void cancelDownload();

private:
    void initDeviceInfo();
    void loadSavedAccount();
    void saveAccount() const;
    void ensureApiReadyLocked();

    const PathManager& m_paths;
    VersionManager& m_versionManager;

    mutable std::mutex m_mutex;
    playapi::device_info m_device;
    std::unique_ptr<playapi::file_login_cache> m_loginCache;
    std::unique_ptr<playapi::login_api> m_loginApi;
    std::unique_ptr<playapi::api> m_playApi;
    playapi::checkin_result m_checkin;
    bool m_apiInitialized = false;

    GoogleAccountInfo m_account;
    bool m_chromeOSMode = false;
    bool m_trialMode = false;
    bool m_keepApks = false;
    std::atomic<bool> m_downloading{false};
    std::atomic<bool> m_cancelRequested{false};
};

} // namespace bedrock
