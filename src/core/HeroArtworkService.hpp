#pragma once

#include "core/PathManager.hpp"
#include <functional>
#include <string>

namespace bedrock {

class HeroArtworkService {
public:
    using UpdateCallback = std::function<void(bool updated, const std::string& imagePath)>;

    explicit HeroArtworkService(const PathManager& paths);

    // Path to cached drop artwork if already downloaded, else empty string.
    std::string cachedArtworkPath() const;

    // Checks launchercontent.mojang.com/v2/games.json at most once per 24 hours
    // (unless force=true) and only downloads the image if the drop URL changed.
    void checkForUpdateAsync(bool force, UpdateCallback onDone);

    // Pure parser for Mojang's games.json payload (unit-testable).
    static std::string parseBedrockHeroUrl(const std::string& jsonText);

private:
    std::filesystem::path artworkPath() const;
    std::filesystem::path metaPath() const;
    void readMeta(std::string& outUrl, std::int64_t& outCheckedAt) const;
    void writeMeta(const std::string& url, std::int64_t checkedAt) const;

    const PathManager& m_paths;
};

} // namespace bedrock
