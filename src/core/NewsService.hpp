#pragma once

#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace bedrock {

struct NewsArticle {
    std::string title;
    std::string summary;
    std::string url;
    std::string imageUrl;
    std::string category;
};

class NewsService {
public:
    using Callback = std::function<void(bool success, std::vector<NewsArticle> articles, const std::string& error)>;
    using ImageCallback = std::function<void(bool ok, const std::string& localPath)>;

    void fetchPageAsync(int page, Callback onDone);
    void fetchImageAsync(const std::string& url,
                         const std::filesystem::path& cacheDir,
                         ImageCallback onDone);
};

} // namespace bedrock
