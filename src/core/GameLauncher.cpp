#include "core/GameLauncher.hpp"

#include <cstdlib>
#include <filesystem>
#include <sstream>

namespace bedrock {

namespace {

constexpr const char* kFilteredWarning =
    "Warn  [Minecraft] NO LOG FILE! - Image failed to load from memory \tReason: unknown image type";
constexpr std::size_t kMaxLogLines = 5000;

} // namespace

GameLauncher::GameLauncher(const PathManager& paths) : m_paths(paths) {}

GameLauncher::~GameLauncher() {
    stop();
}

std::vector<std::string> GameLauncher::splitShellArgs(const std::string& commandline) {
    std::vector<std::string> out;
    char quote = '\0';
    std::string cur;
    for (std::size_t i = 0; i < commandline.size(); ++i) {
        char c = commandline[i];
        if (quote == '\0' && (c == ' ' || c == '\t' || c == '\r' || c == '\n')) {
            if (!cur.empty()) {
                out.push_back(cur);
                cur.clear();
            }
        } else if (c == '"' || c == '\'') {
            if (quote == '\0') {
                quote = c;
            } else if (quote == c) {
                quote = '\0';
            } else {
                cur += c;
            }
        } else if (c == '\\' && i + 1 < commandline.size()) {
            char next = commandline[++i];
            switch (next) {
                case 'n': cur += '\n'; break;
                case 'r': cur += '\r'; break;
                case 't': cur += '\t'; break;
                default: cur += next; break;
            }
        } else {
            cur += c;
        }
    }
    if (!cur.empty()) out.push_back(cur);
    return out;
}

LaunchSpec GameLauncher::buildLaunchCommand(const Profile& profile,
                                            const std::string& versionDir,
                                            const AppConfig& config,
                                            const PathManager& paths,
                                            const std::vector<std::string>& resolvedModDirs,
                                            const std::string& importFilePath,
                                            const std::string& uri) {
    LaunchSpec spec;
    spec.argv.push_back(paths.findClientBinary(config.customClientPath));

    if (!versionDir.empty()) {
        spec.argv.push_back("-dg");
        spec.argv.push_back(versionDir);
    }

    if (profile.dataDirCustom && !profile.dataDir.empty()) {
        spec.argv.push_back("-dd");
        spec.argv.push_back(profile.dataDir);
    } else {
        spec.argv.push_back("-dd");
        spec.argv.push_back(paths.dataDir().string());
    }

    spec.argv.push_back("-dc");
    spec.argv.push_back(paths.cacheDir().string());

    if (!importFilePath.empty()) {
        spec.argv.push_back("-ifp");
        spec.argv.push_back(importFilePath);
    }
    if (!uri.empty()) {
        spec.argv.push_back("-u");
        spec.argv.push_back(uri);
    }
    if (config.trialMode) {
        spec.argv.push_back("-f");
    }

    if (profile.windowCustomSize && profile.windowWidth > 0 && profile.windowHeight > 0) {
        spec.argv.push_back("-ww");
        spec.argv.push_back(std::to_string(profile.windowWidth));
        spec.argv.push_back("-wh");
        spec.argv.push_back(std::to_string(profile.windowHeight));
    }

    if (profile.forceOpenGLES) {
        spec.argv.push_back("-fes");
    }
    if (profile.texturePatch) {
        spec.argv.push_back("-tp");
        spec.argv.push_back("1");
    }
    if (profile.disableFmod) {
        spec.argv.push_back("-df");
    }
    if (profile.emulateTouch) {
        spec.argv.push_back("-et");
    }
    if (config.webrtcDebug) {
        spec.argv.push_back("-drtc");
    }
    if (!config.defaultV8Flags.empty()) {
        spec.argv.push_back("-v8f");
        spec.argv.push_back(config.defaultV8Flags);
    }

    const auto& mods = !resolvedModDirs.empty() ? resolvedModDirs : profile.mods;
    if (!mods.empty()) {
        std::ostringstream joined;
        for (std::size_t i = 0; i < mods.size(); ++i) {
            if (i > 0) joined << ',';
            joined << mods[i];
        }
        spec.argv.push_back("-m");
        spec.argv.push_back(joined.str());
    }

    if (!profile.extraArgs.empty()) {
        auto extra = splitShellArgs(profile.extraArgs);
        spec.argv.insert(spec.argv.end(), extra.begin(), extra.end());
    }

    if (config.softwareRendering || profile.softwareRendering) {
        spec.env["LIBGL_ALWAYS_SOFTWARE"] = "1";
    }
    for (const auto& [k, v] : profile.envVars) {
        if (!k.empty()) {
            spec.env[k] = v;
        }
    }

    return spec;
}

bool GameLauncher::launch(const Profile& profile,
                          const std::string& versionDir,
                          const AppConfig& config,
                          const std::vector<std::string>& resolvedModDirs) {
    if (m_running) return false;

    std::string importFile = m_pendingImportFiles.empty() ? "" : m_pendingImportFiles.front();
    std::string uri = m_pendingUri;
    m_pendingImportFiles.clear();
    m_pendingUri.clear();

    auto spec = buildLaunchCommand(profile, versionDir, config, m_paths, resolvedModDirs, importFile, uri);
    if (spec.argv.empty()) return false;

    GSubprocessLauncher* launcher = g_subprocess_launcher_new(
        static_cast<GSubprocessFlags>(G_SUBPROCESS_FLAGS_STDOUT_PIPE | G_SUBPROCESS_FLAGS_STDERR_MERGE));

    // Route mcpelauncher-client's mcpelauncher-ui-qt credential helper lookup to bedrock-gtk
    {
        std::error_code ec;
        std::filesystem::path selfExe = std::filesystem::read_symlink("/proc/self/exe", ec);
        if (!ec && !selfExe.empty()) {
            std::filesystem::path helperDir = m_paths.cacheDir() / "helper-bin";
            std::filesystem::create_directories(helperDir, ec);
            if (!ec) {
                std::filesystem::path shim = helperDir / "mcpelauncher-ui-qt";
                std::filesystem::remove(shim, ec);
                ec.clear();
                std::filesystem::create_symlink(selfExe, shim, ec);
                if (!ec) {
                    std::string basePath;
                    auto it = spec.env.find("PATH");
                    if (it != spec.env.end()) {
                        basePath = it->second;
                    } else if (const char* envPath = std::getenv("PATH")) {
                        basePath = envPath;
                    }
                    std::string newPath = helperDir.string();
                    if (!basePath.empty()) {
                        newPath += ":" + basePath;
                    }
                    spec.env["PATH"] = std::move(newPath);
                }
            }
        }
    }

    for (const auto& [k, v] : spec.env) {
        g_subprocess_launcher_setenv(launcher, k.c_str(), v.c_str(), TRUE);
    }

    std::vector<const char*> cArgv;
    cArgv.reserve(spec.argv.size() + 1);
    for (const auto& a : spec.argv) cArgv.push_back(a.c_str());
    cArgv.push_back(nullptr);

    GError* error = nullptr;
    m_process = g_subprocess_launcher_spawnv(launcher, cArgv.data(), &error);
    g_object_unref(launcher);

    if (!m_process) {
        std::string msg = "[Bedrock GTK] Failed to launch client: ";
        if (error) {
            msg += error->message;
            g_error_free(error);
        }
        appendLogLine(msg);
        if (m_stateCallback) m_stateCallback(false, -1);
        return false;
    }

    m_running = true;
    m_cancellable = g_cancellable_new();

    std::ostringstream cmdLog;
    cmdLog << "[Bedrock GTK] Launching:";
    for (const auto& a : spec.argv) cmdLog << " " << a;
    appendLogLine(cmdLog.str());

    GInputStream* pipe = g_subprocess_get_stdout_pipe(m_process);
    if (pipe) {
        m_stdoutStream = g_data_input_stream_new(pipe);
        startReadNextLine();
    }

    g_subprocess_wait_async(m_process, m_cancellable, &GameLauncher::onProcessWaitDone, this);
    if (m_stateCallback) m_stateCallback(true, 0);
    return true;
}

void GameLauncher::stop() {
    if (m_process && m_running) {
        g_subprocess_force_exit(m_process);
    }
    if (m_cancellable) {
        g_cancellable_cancel(m_cancellable);
        g_clear_object(&m_cancellable);
    }
    g_clear_object(&m_stdoutStream);
    g_clear_object(&m_process);
    if (m_running) {
        m_running = false;
        appendLogLine("[Bedrock GTK] Game process stopped.");
        if (m_stateCallback) m_stateCallback(false, 0);
    }
}

void GameLauncher::clearLog() {
    m_logBuffer.clear();
}

bool GameLauncher::importFileOrQueue(const std::string& filePath, const AppConfig& config) {
    if (filePath.empty()) return false;
    if (!m_running) {
        m_pendingImportFiles.push_back(filePath);
        return false; // queued until launch
    }
    std::string bin = m_paths.findClientBinary(config.customClientPath);
    const char* argv[] = {bin.c_str(), "-ifp", filePath.c_str(), nullptr};
    GError* err = nullptr;
    GSubprocess* p = g_subprocess_newv(argv, G_SUBPROCESS_FLAGS_NONE, &err);
    if (err) {
        appendLogLine(std::string("[Bedrock GTK] Import failed: ") + err->message);
        g_error_free(err);
        return false;
    }
    g_object_unref(p);
    appendLogLine("[Bedrock GTK] Sent import file to running game: " + filePath);
    return true;
}

bool GameLauncher::openUriOrQueue(const std::string& uri, const AppConfig& config) {
    if (uri.empty()) return false;
    if (!m_running) {
        m_pendingUri = uri;
        return false; // queued until launch
    }
    std::string bin = m_paths.findClientBinary(config.customClientPath);
    const char* argv[] = {bin.c_str(), "-u", uri.c_str(), nullptr};
    GError* err = nullptr;
    GSubprocess* p = g_subprocess_newv(argv, G_SUBPROCESS_FLAGS_NONE, &err);
    if (err) {
        appendLogLine(std::string("[Bedrock GTK] Open URI failed: ") + err->message);
        g_error_free(err);
        return false;
    }
    g_object_unref(p);
    appendLogLine("[Bedrock GTK] Sent URI to running game: " + uri);
    return true;
}

void GameLauncher::appendLogLine(const std::string& line) {
    if (line.find(kFilteredWarning) != std::string::npos) return;
    if (m_logBuffer.size() >= kMaxLogLines) {
        m_logBuffer.erase(m_logBuffer.begin());
    }
    m_logBuffer.push_back(line);
    if (m_logCallback) m_logCallback(line);
}

void GameLauncher::startReadNextLine() {
    if (!m_stdoutStream || !m_cancellable) return;
    g_data_input_stream_read_line_async(
        m_stdoutStream, G_PRIORITY_DEFAULT, m_cancellable, &GameLauncher::onLineRead, this);
}

void GameLauncher::onLineRead(GObject* source, GAsyncResult* res, gpointer userData) {
    auto* self = static_cast<GameLauncher*>(userData);
    GError* err = nullptr;
    gsize len = 0;
    char* line = g_data_input_stream_read_line_finish_utf8(G_DATA_INPUT_STREAM(source), res, &len, &err);
    if (err) {
        g_error_free(err);
        return;
    }
    if (line) {
        self->appendLogLine(std::string(line, len));
        g_free(line);
        self->startReadNextLine();
    }
}

void GameLauncher::onProcessWaitDone(GObject* source, GAsyncResult* res, gpointer userData) {
    auto* self = static_cast<GameLauncher*>(userData);
    GError* err = nullptr;
    g_subprocess_wait_finish(G_SUBPROCESS(source), res, &err);
    if (err) {
        g_error_free(err);
        return;
    }
    int exitCode = 0;
    if (g_subprocess_get_if_exited(G_SUBPROCESS(source))) {
        exitCode = g_subprocess_get_exit_status(G_SUBPROCESS(source));
    } else if (g_subprocess_get_if_signaled(G_SUBPROCESS(source))) {
        exitCode = 128 + g_subprocess_get_term_sig(G_SUBPROCESS(source));
    }
    self->handleProcessExited(exitCode);
}

void GameLauncher::handleProcessExited(int exitCode) {
    m_running = false;
    g_clear_object(&m_cancellable);
    g_clear_object(&m_stdoutStream);
    g_clear_object(&m_process);

    appendLogLine("[Bedrock GTK] Process exited with status " + std::to_string(exitCode));
    if (m_stateCallback) m_stateCallback(false, exitCode);
}

} // namespace bedrock
