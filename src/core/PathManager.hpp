#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace bedrock {

struct DiskUsageInfo {
    std::uint64_t versionsBytes = 0;
    std::uint64_t worldsBytes = 0;
    std::uint64_t modsBytes = 0;
    std::uint64_t cacheBytes = 0;
};

class PathManager {
public:
    PathManager();
    explicit PathManager(std::filesystem::path dataRoot,
                         std::filesystem::path configRoot,
                         std::filesystem::path cacheRoot);

    const std::filesystem::path& dataDir() const { return m_dataDir; }
    const std::filesystem::path& configDir() const { return m_configDir; }
    const std::filesystem::path& cacheDir() const { return m_cacheDir; }

    std::filesystem::path versionsDir() const { return m_dataDir / "versions"; }
    std::filesystem::path profilesDir() const { return m_dataDir / "profiles"; }
    std::filesystem::path profilesJsonPath() const { return profilesDir() / "profiles.json"; }
    std::filesystem::path profilesIniPath() const { return profilesDir() / "profiles.ini"; }
    std::filesystem::path modsDir() const { return m_dataDir / "mods"; }
    std::filesystem::path apksDir() const { return m_dataDir / "apks"; }
    std::filesystem::path worldsDir() const { return worldsDirFor(m_dataDir); }
    std::filesystem::path resourcePacksDir() const { return resourcePacksDirFor(m_dataDir); }
    std::filesystem::path behaviorPacksDir() const { return behaviorPacksDirFor(m_dataDir); }
    std::filesystem::path gamecontrollerDbPath() const { return m_dataDir / "gamecontrollerdb.txt"; }
    std::filesystem::path settingsJsonPath() const { return m_configDir / "settings.json"; }
    std::filesystem::path playTokenCachePath() const { return m_cacheDir / "playapi_token_cache.conf"; }
    std::filesystem::path playAccountPath() const { return m_configDir / "google_account.json"; }

    static std::filesystem::path worldsDirFor(const std::filesystem::path& root) {
        return root / "games" / "com.mojang" / "minecraftWorlds";
    }
    static std::filesystem::path resourcePacksDirFor(const std::filesystem::path& root) {
        return root / "games" / "com.mojang" / "resource_packs";
    }
    static std::filesystem::path behaviorPacksDirFor(const std::filesystem::path& root) {
        return root / "games" / "com.mojang" / "behavior_packs";
    }

    void ensureDirectories() const;

    std::string findClientBinary(const std::string& customPath = "") const;
    std::vector<std::string> supportedAbis() const;
    std::string primaryAbi() const;

    DiskUsageInfo computeDiskUsage() const;
    bool clearCache() const;

    static std::uint64_t directorySize(const std::filesystem::path& dir);
    static std::string formatBytes(std::uint64_t bytes);

private:
    std::filesystem::path m_dataDir;
    std::filesystem::path m_configDir;
    std::filesystem::path m_cacheDir;
};

} // namespace bedrock
