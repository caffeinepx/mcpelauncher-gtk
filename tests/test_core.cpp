#include "core/ConfigStore.hpp"
#include "core/GameLauncher.hpp"
#include "core/HeroArtworkService.hpp"
#include "core/ModManager.hpp"
#include "core/PathManager.hpp"
#include "core/ProfileManager.hpp"
#include "core/VersionManager.hpp"

#include <algorithm>
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>

namespace fs = std::filesystem;

namespace {

bool containsArgPair(const std::vector<std::string>& argv, const std::string& flag, const std::string& value) {
    for (std::size_t i = 0; i + 1 < argv.size(); ++i) {
        if (argv[i] == flag && argv[i + 1] == value) return true;
    }
    return false;
}

bool containsArg(const std::vector<std::string>& argv, const std::string& flag) {
    return std::find(argv.begin(), argv.end(), flag) != argv.end();
}

void testConfigStoreRoundTrip(const fs::path& tmp) {
    bedrock::PathManager paths(tmp / "data", tmp / "config", tmp / "cache");
    paths.ensureDirectories();

    {
        bedrock::ConfigStore store(paths);
        assert(store.config().iconPack == "solar");
        assert(!store.config().showSidebarExitButton);
        store.config().keepLauncherOpen = false;
        store.config().showGameLogOnLaunch = true;
        store.config().downloadBetaVersions = true;
        store.config().softwareRendering = true;
        store.config().preferredArch = "x86_64";
        store.config().customClientPath = "/usr/bin/mcpelauncher-client";
        store.config().defaultV8Flags = "--expose-gc";
        store.config().webrtcDebug = true;
        store.config().uiTheme = "minecraft";
        store.config().iconPack = "plumpy";
        store.config().showSidebarExitButton = true;
        store.config().heroBackgroundMode = "custom";
        store.config().customHeroImagePath = "/tmp/my-bg.png";
        store.config().showHeroLogo = false;
        store.config().heroLogoSize = 110;
        store.config().heroLogoPosition = "center";
        store.config().chromeOSMode = true;
        store.config().trialMode = true;
        store.config().keepApks = true;
        assert(store.save());
    }

    {
        bedrock::ConfigStore reloaded(paths);
        assert(!reloaded.config().keepLauncherOpen);
        assert(reloaded.config().showGameLogOnLaunch);
        assert(reloaded.config().downloadBetaVersions);
        assert(reloaded.config().softwareRendering);
        assert(reloaded.config().preferredArch == "x86_64");
        assert(reloaded.config().customClientPath == "/usr/bin/mcpelauncher-client");
        assert(reloaded.config().defaultV8Flags == "--expose-gc");
        assert(reloaded.config().webrtcDebug);
        assert(reloaded.config().uiTheme == "minecraft");
        assert(reloaded.config().iconPack == "plumpy");
        assert(reloaded.config().showSidebarExitButton);
        assert(reloaded.config().heroBackgroundMode == "custom");
        assert(reloaded.config().customHeroImagePath == "/tmp/my-bg.png");
        assert(!reloaded.config().showHeroLogo);
        assert(reloaded.config().heroLogoSize == 110);
        assert(reloaded.config().heroLogoPosition == "center");
        assert(reloaded.config().chromeOSMode);
        assert(reloaded.config().trialMode);
        assert(reloaded.config().keepApks);
    }
    std::cout << "[PASS] ConfigStore round-trip\n";
}

void testProfileManagerRoundTrip(const fs::path& tmp) {
    bedrock::PathManager paths(tmp / "data", tmp / "config", tmp / "cache");
    paths.ensureDirectories();

    {
        bedrock::ProfileManager pm(paths);
        assert(pm.profiles().size() == 1);
        assert(pm.activeProfile()->name == "Default");

        bedrock::Profile smp;
        smp.name = "Survival SMP";
        smp.versionType = bedrock::VersionType::LockedCode;
        smp.versionCode = 982607101;
        smp.arch = "x86_64";
        smp.windowCustomSize = true;
        smp.windowWidth = 1920;
        smp.windowHeight = 1080;
        smp.forceOpenGLES = true;
        smp.texturePatch = true;
        smp.disableFmod = true;
        smp.emulateTouch = true;
        smp.softwareRendering = true;
        smp.envVars["MESA_GL_VERSION_OVERRIDE"] = "4.6";
        smp.envVars["force_gl_renderer"] = "\"Adreno (TM) 710\"";
        smp.mods = {"/tmp/mods/ZoomMod/1.0/x86_64/"};

        assert(pm.addProfile(smp));
        assert(pm.setActiveProfile("Survival SMP"));
    }

    {
        // Verify profiles.ini was written in Qt6 QSettings format
        assert(fs::exists(paths.profilesIniPath()));
        bedrock::ProfileManager reloaded(paths);
        assert(reloaded.profiles().size() == 2);
        assert(reloaded.activeProfile()->name == "Survival SMP");
        const auto* smp = reloaded.findByName("Survival SMP");
        assert(smp != nullptr);
        assert(smp->versionType == bedrock::VersionType::LockedCode);
        assert(smp->versionCode == 982607101);
        assert(smp->arch == "x86_64");
        assert(smp->windowCustomSize && smp->windowWidth == 1920 && smp->windowHeight == 1080);
        assert(smp->forceOpenGLES && smp->texturePatch && smp->disableFmod && smp->emulateTouch);
        assert(smp->envVars.at("MESA_GL_VERSION_OVERRIDE") == "4.6");
        assert(smp->envVars.at("force_gl_renderer") == "\"Adreno (TM) 710\"");
        assert(smp->mods.size() == 1 && smp->mods[0] == "/tmp/mods/ZoomMod/1.0/x86_64/");

        // Deleting Default must fail; deleting custom profile must succeed
        assert(!reloaded.deleteProfile("Default"));
        assert(reloaded.deleteProfile("Survival SMP"));
        assert(reloaded.profiles().size() == 1);
    }
    std::cout << "[PASS] ProfileManager 1:1 profiles.ini round-trip\n";
}

void testBuildLaunchCommand(const fs::path& tmp) {
    bedrock::PathManager paths(tmp / "data", tmp / "config", tmp / "cache");
    bedrock::AppConfig cfg;
    cfg.customClientPath = "/usr/bin/mcpelauncher-client";
    cfg.softwareRendering = false;
    cfg.defaultV8Flags = "--max-old-space-size=2048";
    cfg.webrtcDebug = true;
    cfg.trialMode = true;

    bedrock::Profile prof;
    prof.name = "Test";
    prof.dataDirCustom = true;
    prof.dataDir = "/tmp/custom-mcpe-data";
    prof.windowCustomSize = true;
    prof.windowWidth = 1280;
    prof.windowHeight = 720;
    prof.forceOpenGLES = true;
    prof.texturePatch = true;
    prof.disableFmod = true;
    prof.emulateTouch = true;
    prof.softwareRendering = true;
    prof.extraArgs = "--extra-flag \"hello world\"";
    prof.envVars["CUSTOM_VAR"] = "42";

    auto spec = bedrock::GameLauncher::buildLaunchCommand(
        prof, "/tmp/versions/1.21.73", cfg, paths, {"/tmp/mods/modA", "/tmp/mods/modB"},
        "/tmp/world.mcworld", "minecraft://?addExternalServer=Test|127.0.0.1:19132");

    assert(containsArgPair(spec.argv, "-dg", "/tmp/versions/1.21.73"));
    assert(containsArgPair(spec.argv, "-dd", "/tmp/custom-mcpe-data"));
    assert(containsArgPair(spec.argv, "-dc", paths.cacheDir().string()));
    assert(containsArgPair(spec.argv, "-ifp", "/tmp/world.mcworld"));
    assert(containsArgPair(spec.argv, "-u", "minecraft://?addExternalServer=Test|127.0.0.1:19132"));
    assert(containsArg(spec.argv, "-f"));
    assert(containsArgPair(spec.argv, "-ww", "1280"));
    assert(containsArgPair(spec.argv, "-wh", "720"));
    assert(containsArg(spec.argv, "-fes"));
    assert(containsArgPair(spec.argv, "-tp", "1"));
    assert(containsArg(spec.argv, "-df"));
    assert(containsArg(spec.argv, "-et"));
    assert(containsArg(spec.argv, "-drtc"));
    assert(containsArgPair(spec.argv, "-v8f", "--max-old-space-size=2048"));
    assert(containsArgPair(spec.argv, "-m", "/tmp/mods/modA,/tmp/mods/modB"));
    assert(containsArg(spec.argv, "--extra-flag"));
    assert(containsArg(spec.argv, "hello world"));
    assert(spec.env.at("LIBGL_ALWAYS_SOFTWARE") == "1");
    assert(spec.env.at("CUSTOM_VAR") == "42");
    std::cout << "[PASS] GameLauncher::buildLaunchCommand\n";
}

void testVersionManagerLocalScan(const fs::path& tmp) {
    bedrock::PathManager paths(tmp / "data", tmp / "config", tmp / "cache");
    paths.ensureDirectories();

    fs::path verDir = paths.versionsDir() / "1.21.73";
    fs::create_directories(verDir / "lib" / "x86_64");
    {
        std::ofstream f(verDir / "lib" / "x86_64" / "libminecraftpe.so");
        f << "stub-so";
    }

    bedrock::VersionManager vm(paths);
    assert(vm.installedVersions().size() == 1);
    assert(vm.installedVersions()[0].directoryName == "1.21.73");
    assert(vm.installedVersions()[0].archs.size() == 1);
    assert(vm.installedVersions()[0].archs[0] == "x86_64");
    assert(fs::exists(paths.versionsDir() / "versions.ini"));
    assert(vm.deleteVersion("1.21.73"));
    assert(vm.installedVersions().empty());
    std::cout << "[PASS] VersionManager local scan, versions.ini sync & delete\n";
}

void testModManagerMetadataAndToggle(const fs::path& tmp) {
    bedrock::PathManager paths(tmp / "data", tmp / "config", tmp / "cache");
    paths.ensureDirectories();

    fs::path modDir = paths.modsDir() / "mcpelauncher-updates" / "1.26.45.1" / "x86_64";
    fs::create_directories(modDir);
    {
        std::ofstream f(modDir / "mod.json");
        f << R"({"metadata":{"name":"mcpelauncher-updates","description":"Allows newer versions","image":"https://example.com/icon.png","url":"https://example.com"},"version":{"version":"1.26.45.1"},"arch":"x86_64"})";
    }

    bedrock::ModManager mm(paths);
    assert(mm.mods().size() == 1);
    assert(mm.mods()[0].name == "mcpelauncher-updates");
    assert(mm.mods()[0].description == "Allows newer versions");
    assert(mm.mods()[0].imageUrl == "https://example.com/icon.png");
    assert(mm.isModInstalled("mcpelauncher-updates", "1.26.45.1", "x86_64"));

    std::vector<std::string> legacyProfileMods = {modDir.string() + "/", "deleted-ghost-mod.so"};
    assert(bedrock::ModManager::isModEnabledInProfile(legacyProfileMods, mm.mods()[0]));
    assert(mm.resolveEnabledModDirs(legacyProfileMods).size() == 1);

    bedrock::ProfileManager pm(paths);
    pm.activeProfile()->mods = legacyProfileMods;
    pm.save();
    assert(pm.pruneMissingMods(mm));
    assert(pm.activeProfile()->mods.size() == 1);
    assert(pm.activeProfile()->mods[0] == modDir.string() + "/");

    bedrock::ModManager::setModEnabledInProfile(legacyProfileMods, mm.mods()[0], false, paths.modsDir().string());
    assert(!bedrock::ModManager::isModEnabledInProfile(legacyProfileMods, mm.mods()[0]));
    std::cout << "[PASS] ModManager metadata, ghost pruning & profile toggle\n";
}

void testHeroArtworkParsing() {
    const std::string sampleBedrock = R"({
        "version": 1,
        "entries": [
            {"productId": "bedrock", "heroImage": {"url": "/v2/images/MinecraftDeepFreezeLauncher1640x758.png"}},
            {"productId": "java", "heroImage": {"url": "/v2/images/Other.png"}}
        ]
    })";
    assert(bedrock::HeroArtworkService::parseBedrockHeroUrl(sampleBedrock) ==
           "https://launchercontent.mojang.com/v2/images/MinecraftDeepFreezeLauncher1640x758.png");

    const std::string sampleJavaFallback = R"({
        "version": 1,
        "entries": [
            {"productId": "java", "heroImage": {"url": "https://cdn.example.com/drop.png"}}
        ]
    })";
    assert(bedrock::HeroArtworkService::parseBedrockHeroUrl(sampleJavaFallback) ==
           "https://cdn.example.com/drop.png");

    std::cout << "[PASS] HeroArtworkService games.json parsing\n";
}

} // namespace

int main() {
    fs::path tmp = fs::temp_directory_path() / "bedrock-gtk-test-suite";
    std::error_code ec;
    fs::remove_all(tmp, ec);

    testConfigStoreRoundTrip(tmp);
    testProfileManagerRoundTrip(tmp);
    testBuildLaunchCommand(tmp);
    testVersionManagerLocalScan(tmp);
    testModManagerMetadataAndToggle(tmp);
    testHeroArtworkParsing();

    fs::remove_all(tmp, ec);
    std::cout << "All bedrock-core unit tests passed!\n";
    return 0;
}
