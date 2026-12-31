#include "ui/BedrockApp.hpp"
#include "ui/GoogleCredentialsPrompt.hpp"

#include <cstring>
#include <string>

int main(int argc, char** argv) {
    bool requestGoogleCreds = false;
    std::string modPath;

    for (int i = 1; i < argc; ++i) {
        if (!argv[i]) continue;
        if (std::strcmp(argv[i], "--request-google-credentials") == 0) {
            requestGoogleCreds = true;
        } else if (std::strcmp(argv[i], "--mod") == 0 && i + 1 < argc && argv[i + 1]) {
            modPath = argv[++i];
        } else if (std::strncmp(argv[i], "--mod=", 6) == 0) {
            modPath = argv[i] + 6;
        }
    }

    if (requestGoogleCreds) {
        return bedrock::runGoogleCredentialsPrompt(modPath);
    }

    bedrock::BedrockApp app;
    return app.run(argc, argv);
}
