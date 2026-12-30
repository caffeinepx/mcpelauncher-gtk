#pragma once

#include "core/ConfigStore.hpp"
#include "core/PathManager.hpp"
#include "core/ProfileManager.hpp"
#include <functional>
#include <gio/gio.h>
#include <map>
#include <string>
#include <vector>

namespace bedrock {

struct LaunchSpec {
    std::vector<std::string> argv;
    std::map<std::string, std::string> env;
};

class GameLauncher {
public:
    using LogCallback = std::function<void(const std::string& line)>;
    using StateCallback = std::function<void(bool running, int exitCode)>;

    explicit GameLauncher(const PathManager& paths);
    ~GameLauncher();

    static LaunchSpec buildLaunchCommand(const Profile& profile,
                                         const std::string& versionDir,
                                         const AppConfig& config,
                                         const PathManager& paths,
                                         const std::vector<std::string>& resolvedModDirs = {},
                                         const std::string& importFilePath = "",
                                         const std::string& uri = "");

    static std::vector<std::string> splitShellArgs(const std::string& commandline);

    bool launch(const Profile& profile,
                const std::string& versionDir,
                const AppConfig& config,
                const std::vector<std::string>& resolvedModDirs = {});
    void stop();
    bool isRunning() const { return m_running; }

    // Import world/pack (.mcworld/.mcpack/...) or open minecraft:// URI
    bool importFileOrQueue(const std::string& filePath, const AppConfig& config);
    bool openUriOrQueue(const std::string& uri, const AppConfig& config);
    std::size_t pendingImportCount() const { return m_pendingImportFiles.size(); }
    const std::string& pendingUri() const { return m_pendingUri; }

    void setLogCallback(LogCallback cb) { m_logCallback = std::move(cb); }
    void setStateCallback(StateCallback cb) { m_stateCallback = std::move(cb); }

    const std::vector<std::string>& logBuffer() const { return m_logBuffer; }
    void clearLog();

private:
    void startReadNextLine();
    void appendLogLine(const std::string& line);
    void handleProcessExited(int exitCode);

    static void onLineRead(GObject* source, GAsyncResult* res, gpointer userData);
    static void onProcessWaitDone(GObject* source, GAsyncResult* res, gpointer userData);

    const PathManager& m_paths;
    GSubprocess* m_process = nullptr;
    GDataInputStream* m_stdoutStream = nullptr;
    GCancellable* m_cancellable = nullptr;
    bool m_running = false;
    std::vector<std::string> m_pendingImportFiles;
    std::string m_pendingUri;
    std::vector<std::string> m_logBuffer;
    LogCallback m_logCallback;
    StateCallback m_stateCallback;
};

} // namespace bedrock
