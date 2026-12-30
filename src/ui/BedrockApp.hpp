#pragma once

#include <adwaita.h>
#include <memory>

namespace bedrock {

class MainWindow;
struct AppContext;

class BedrockApp {
public:
    BedrockApp();
    ~BedrockApp();

    int run(int argc, char** argv);

private:
    static void onStartup(GApplication* app, gpointer userData);
    static void onActivate(GApplication* app, gpointer userData);

    AdwApplication* m_app = nullptr;
    std::unique_ptr<AppContext> m_ctx;
    std::unique_ptr<MainWindow> m_window;
};

} // namespace bedrock
