#pragma once

#include "core/PathManager.hpp"
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace bedrock {

struct InstalledVersion {
    std::string directoryName;
    std::string fullPath;
    std::string versionName;
    int versionCode = 0;
    std::vector<std::string> archs;
    std::uint64_t sizeBytes = 0;
};

struct RemoteVersion {
    int versionCode = 0;
    std::string versionName;
    std::string arch;
    bool isBeta = false;
};

class VersionManager {
public:
    using ProgressCallback = std::function<void(double fraction, const std::string& status)>;
    using CompletionCallback = std::function<void(bool success, const std::string& message)>;
    using RemoteListCallback = std::function<void(bool success, std::vector<RemoteVersion> versions, const std::string& error)>;

    explicit VersionManager(const PathManager& paths);

    void scanInstalled();
    bool saveVersionsIni() const;
    const std::vector<InstalledVersion>& installedVersions() const { return m_installed; }
    const InstalledVersion* findByDirName(const std::string& dirName) const;
    const InstalledVersion* findByCode(int code) const;
    const InstalledVersion* latestInstalled() const;

    bool deleteVersion(const std::string& dirName);

    // Async APK / split APK import using mcpelauncher-extract + mcpelauncher-apkinfo
    void importApksAsync(std::vector<std::string> apkPaths,
                         ProgressCallback onProgress,
                         CompletionCallback onDone,
                         int expectedVersionCode = 0);

    // Async fetch of upstream mcpelauncher-versiondb
    void fetchRemoteCatalogAsync(const std::string& arch, RemoteListCallback onDone);

private:
    static bool parseManifestFromDirectory(const std::filesystem::path& dir,
                                           std::string& outVersionName,
                                           int& outVersionCode);
    static std::vector<std::string> detectArchs(const std::filesystem::path& dir);

    const PathManager& m_paths;
    std::vector<InstalledVersion> m_installed;
};

} // namespace bedrock
