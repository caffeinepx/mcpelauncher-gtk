#include "core/PathManager.hpp"

#include <EnvPathUtil.h>
#include <cstdlib>
#include <iomanip>
#include <sstream>
#include <unistd.h>

namespace fs = std::filesystem;

namespace bedrock {

namespace {

fs::path xdgOrHome(const char* envVar, const char* homeSubdir) {
    if (const char* val = std::getenv(envVar); val && *val) {
        return fs::path(val);
    }
    if (const char* home = std::getenv("HOME"); home && *home) {
        return fs::path(home) / homeSubdir;
    }
    return fs::temp_directory_path();
}

} // namespace

PathManager::PathManager()
    : m_dataDir(xdgOrHome("XDG_DATA_HOME", ".local/share") / "mcpelauncher"),
      m_configDir(xdgOrHome("XDG_CONFIG_HOME", ".config") / "bedrock-gtk"),
      m_cacheDir(xdgOrHome("XDG_CACHE_HOME", ".cache") / "bedrock-gtk") {}

PathManager::PathManager(fs::path dataRoot, fs::path configRoot, fs::path cacheRoot)
    : m_dataDir(std::move(dataRoot)),
      m_configDir(std::move(configRoot)),
      m_cacheDir(std::move(cacheRoot)) {}

void PathManager::ensureDirectories() const {
    std::error_code ec;
    fs::create_directories(m_dataDir, ec);
    fs::create_directories(versionsDir(), ec);
    fs::create_directories(profilesDir(), ec);
    fs::create_directories(modsDir(), ec);
    fs::create_directories(apksDir(), ec);
    fs::create_directories(m_configDir, ec);
    fs::create_directories(m_cacheDir, ec);
}

std::string PathManager::findClientBinary(const std::string& customPath) const {
    if (!customPath.empty() && ::access(customPath.c_str(), X_OK) == 0) {
        return customPath;
    }

    // Prefer a locally bundled/built core right next to the running bedrock-gtk binary
    std::error_code ec;
    fs::path exePath = fs::read_symlink("/proc/self/exe", ec);
    if (!ec && !exePath.empty()) {
        fs::path exeDir = exePath.parent_path();
        const fs::path localCandidates[] = {
            exeDir / "mcpelauncher-client",
            exeDir / "core" / "bin" / "mcpelauncher-client",
        };
        for (const auto& lc : localCandidates) {
            if (::access(lc.c_str(), X_OK) == 0) {
                return lc.string();
            }
        }
    }

    std::string found;
    if (EnvPathUtil::findInPath("mcpelauncher-client", found) && !found.empty()) {
        return found;
    }

    const char* candidates[] = {
        "/usr/bin/mcpelauncher-client",
        "/usr/local/bin/mcpelauncher-client",
        "/app/bin/mcpelauncher-client"
    };
    for (const char* candidate : candidates) {
        if (::access(candidate, X_OK) == 0) {
            return candidate;
        }
    }
    return "mcpelauncher-client";
}

std::vector<std::string> PathManager::supportedAbis() const {
#if defined(__x86_64__)
    return {"x86_64", "x86"};
#elif defined(__i386__)
    return {"x86"};
#elif defined(__aarch64__)
    return {"arm64-v8a", "armeabi-v7a"};
#elif defined(__arm__)
    return {"armeabi-v7a"};
#else
    return {"x86_64"};
#endif
}

std::string PathManager::primaryAbi() const {
    auto abis = supportedAbis();
    return abis.empty() ? "x86_64" : abis.front();
}

std::uint64_t PathManager::directorySize(const fs::path& dir) {
    std::error_code ec;
    if (!fs::exists(dir, ec) || !fs::is_directory(dir, ec)) {
        return 0;
    }
    std::uint64_t total = 0;
    for (auto it = fs::recursive_directory_iterator(dir, fs::directory_options::skip_permission_denied, ec);
         it != fs::recursive_directory_iterator(); it.increment(ec)) {
        if (ec) {
            ec.clear();
            continue;
        }
        if (it->is_regular_file(ec)) {
            total += it->file_size(ec);
        }
    }
    return total;
}

DiskUsageInfo PathManager::computeDiskUsage() const {
    DiskUsageInfo info;
    info.versionsBytes = directorySize(versionsDir());
    info.worldsBytes = directorySize(worldsDir());
    info.modsBytes = directorySize(modsDir());
    info.cacheBytes = directorySize(m_cacheDir) + directorySize(apksDir());
    return info;
}

bool PathManager::clearCache() const {
    std::error_code ec;
    bool ok = true;
    for (const auto& dir : {m_cacheDir, apksDir()}) {
        if (!fs::exists(dir, ec)) continue;
        for (const auto& entry : fs::directory_iterator(dir, ec)) {
            if (entry.path() == playTokenCachePath()) {
                continue; // preserve Play auth cache
            }
            fs::remove_all(entry.path(), ec);
            if (ec) {
                ok = false;
                ec.clear();
            }
        }
    }
    return ok;
}

std::string PathManager::formatBytes(std::uint64_t bytes) {
    constexpr const char* units[] = {"B", "KB", "MB", "GB", "TB"};
    double value = static_cast<double>(bytes);
    int unit = 0;
    while (value >= 1024.0 && unit < 4) {
        value /= 1024.0;
        ++unit;
    }
    std::ostringstream oss;
    oss << std::fixed << std::setprecision(unit == 0 ? 0 : 1) << value << " " << units[unit];
    return oss.str();
}

} // namespace bedrock
