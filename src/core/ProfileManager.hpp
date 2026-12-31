#pragma once

#include "core/PathManager.hpp"
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace bedrock {

class ModManager;

enum class VersionType {
    LatestGooglePlay,
    LockedCode,
    LockedDir
};

struct Profile {
    std::string name = "Default";
    bool nameLocked = false;

    VersionType versionType = VersionType::LatestGooglePlay;
    int versionCode = 0;
    std::string versionDirName;
    std::string arch;

    bool windowCustomSize = false;
    int windowWidth = 720;
    int windowHeight = 480;

    bool dataDirCustom = false;
    std::string dataDir;

    bool texturePatch = false;
    bool forceOpenGLES = false;
    bool disableFmod = false;
    bool emulateTouch = false;
    bool softwareRendering = false;

    std::string account = "Store";
    std::string backend;

    std::string extraArgs;
    std::map<std::string, std::string> envVars;
    std::vector<std::string> mods;
};

class ProfileManager {
public:
    explicit ProfileManager(const PathManager& paths);

    bool load();
    bool save() const;

    const std::vector<Profile>& profiles() const { return m_profiles; }
    const std::string& activeProfileName() const { return m_activeName; }

    Profile* activeProfile();
    const Profile* activeProfile() const;
    Profile* findByName(const std::string& name);
    const Profile* findByName(const std::string& name) const;

    bool setActiveProfile(const std::string& name);
    bool addProfile(Profile profile);
    bool updateProfile(const std::string& originalName, const Profile& updated);
    bool deleteProfile(const std::string& name);
    bool pruneMissingMods(const ModManager& mods);

    static bool isValidName(const std::string& name);

private:
    void ensureDefaultProfile();
    bool loadFromIni();
    bool loadFromLegacyJson();

    const PathManager& m_paths;
    std::vector<Profile> m_profiles;
    std::string m_activeName = "Default";
};

} // namespace bedrock
