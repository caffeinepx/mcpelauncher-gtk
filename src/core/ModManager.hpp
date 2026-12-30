#pragma once

#include "core/PathManager.hpp"
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace bedrock {

struct ModEntry {
    std::string id;        // relative path under mods/ or filename
    std::string name;
    std::string version;
    std::string arch;
    std::string fullPath;  // directory passed to mcpelauncher-client -m
    std::string description;
    std::string imageUrl;
    std::string homepageUrl;
};

struct RemoteModVersion {
    std::string version;
    std::map<std::string, std::string> assets; // arch -> download URL
};

struct RemoteMod {
    std::string name;
    std::string description;
    std::string imageUrl;
    std::string homepageUrl;
    std::vector<RemoteModVersion> versions;
};

class ModManager {
public:
    using CatalogCallback = std::function<void(bool ok, std::vector<RemoteMod> mods, const std::string& error)>;
    using ProgressCallback = std::function<void(double fraction, const std::string& status)>;
    using CompletionCallback = std::function<void(bool ok, const std::string& message)>;
    using IconCallback = std::function<void(const std::string& localPath)>;

    explicit ModManager(const PathManager& paths);

    void scan();
    const std::vector<ModEntry>& mods() const { return m_mods; }

    bool isModInstalled(const std::string& name, const std::string& version, const std::string& arch) const;
    bool isAnyVersionInstalled(const std::string& name) const;
    std::string modFolderPath(const std::string& name, const std::string& version, const std::string& arch) const;

    static bool isModEnabledInProfile(const std::vector<std::string>& profileMods, const ModEntry& mod);
    static void setModEnabledInProfile(std::vector<std::string>& profileMods,
                                       const ModEntry& mod,
                                       bool enabled,
                                       const std::string& modsRootPrefix = "");

    bool installModFile(const std::string& sourcePath, std::string& outError);
    bool removeMod(const std::string& id);
    bool removeModVersion(const std::string& name, const std::string& version, const std::string& arch);
    std::vector<std::string> resolveEnabledModDirs(const std::vector<std::string>& enabledIds) const;

    // Remote ModDB (https://github.com/minecraft-linux/mcpelauncher-moddb)
    void fetchCatalogAsync(CatalogCallback onDone);
    void downloadModAsync(const RemoteMod& mod,
                          const RemoteModVersion& ver,
                          const std::string& arch,
                          ProgressCallback onProgress,
                          CompletionCallback onDone);
    void fetchModIconAsync(const std::string& modName,
                           const std::string& imageUrl,
                           IconCallback onDone);

private:
    const PathManager& m_paths;
    std::vector<ModEntry> m_mods;
};

} // namespace bedrock
