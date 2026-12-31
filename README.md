<div align="center">

<img src="data/icons/io.github.bedrockgtk.Launcher.svg" width="120" alt="mcpelauncher-gtk icon">

# mcpelauncher-gtk

**Native GNOME GTK4 / Libadwaita launcher UI for Minecraft: Bedrock Edition on Linux.**

<a href="LICENSE"><img alt="GPL-3.0 license" src="https://img.shields.io/github/license/caffeinepx/mcpelauncher-gtk"></a>
<img alt="Linux" src="https://img.shields.io/badge/platform-Linux-FCC624?logo=linux&logoColor=black">
<img alt="GTK4 + Libadwaita" src="https://img.shields.io/badge/GTK4-Libadwaita-4A86CF?logo=gnome&logoColor=white">
<img alt="Wayland" src="https://img.shields.io/badge/Wayland-native-FFBC00?logo=wayland&logoColor=black">
<img alt="C++20" src="https://img.shields.io/badge/built%20with-C%2B%2B20-00599C?logo=cplusplus&logoColor=white">
<img alt="Zero Qt" src="https://img.shields.io/badge/Qt-none-2EC27E">

</div>

A native Wayland GTK4 / Libadwaita replacement for `mcpelauncher-ui-qt`, built directly on top of the non-Qt C++ backend libraries from [`mcpelauncher-ui-manifest`](https://github.com/minecraft-linux/mcpelauncher-ui-manifest) (`v1.8.9`). It follows your GNOME desktop theme and accent colour out of the box (with an optional Minecraft emerald theme), shares `~/.local/share/mcpelauncher` with existing installs, and links zero Qt libraries.

## Features

- **Native Wayland & GNOME styling**: built with `AdwNavigationSplitView`, GTK4, Libadwaita, and WebKitGTK 6.0 so system themes, translucency, and accent colours apply natively.
- **Full-bleed Play screen**: automatically fetches and caches the current official Minecraft drop hero artwork from Mojang's launcher feed (checked at most once every 24 hours), with custom background image support and a resizable/repositionable Minecraft logo overlay.
- **Switchable icon packs**: ships with **Solar** (default), **Plumpy**, and **Iconsax**, tinted live to your GTK foreground and accent colours.
- **Complete version catalog**: supports offline APK/split-APK import and Google Play downloads across all releases from `0.5.0` through `1.21.x` and yearly `26.x+` drops, grouped into collapsible major-release accordions with an optional beta toggle.
- **Mod browser & manager**: browse, install, toggle per profile, and remove mods directly from the official ModDB feed or local archives.
- **News, live Game Log & Tools**: Minecraft.net news cards with faded-edge artwork, live filterable Game Log, Profile Editor, Troubleshooter, Gamepad Tool, ChromeOS/Trial mode toggles, and world/pack/URI import.
- **Privacy-first account row**: Google Play account email is fully masked in Settings until clicked to reveal.

## Requirements

- Linux desktop (Wayland or X11).
- `mcpelauncher-client` (from [`mcpelauncher-manifest`](https://github.com/minecraft-linux/mcpelauncher-manifest)) installed on your system to run Minecraft itself.
- Runtime libraries: GTK4, Libadwaita (`>= 1.5`), WebKitGTK 6.0, `libsoup-3.0`, `json-glib`, `libzip`, `libcurl`, `protobuf`.

## Install

Prebuilt packages (`.AppImage`, `.deb`, `.rpm`, `.flatpak`, and `.tar.gz`) are published on the [Releases](https://github.com/caffeinepx/mcpelauncher-gtk/releases) page.

### AppImage (all-in-one Core + UI)

Bundles both `mcpelauncher-client` (SDL3 core runtime) and `bedrock-gtk` (GTK4 UI) in a single portable file with zero Qt and no separate core installation required:

```sh
chmod +x mcpelauncher-gtk-1.8.9-x86_64.AppImage
./mcpelauncher-gtk-1.8.9-x86_64.AppImage
```

### Debian / Ubuntu (`.deb`)

```sh
sudo apt install ./mcpelauncher-gtk_1.8.9_amd64.deb
```

### Fedora / RHEL (`.rpm`)

```sh
sudo dnf install ./mcpelauncher-gtk-1.8.9-1.x86_64.rpm
```

### Flatpak (`.flatpak`)

```sh
flatpak install --user ./mcpelauncher-gtk-1.8.9-x86_64.flatpak
flatpak run io.github.bedrockgtk.Launcher
```

### Portable tarball (`.tar.gz`)

```sh
tar -xf mcpelauncher-gtk-1.8.9-linux-x86_64.tar.gz
./mcpelauncher-gtk-1.8.9-linux-x86_64/bin/bedrock-gtk
```

### Build from source

```sh
git clone --recursive https://github.com/caffeinepx/mcpelauncher-gtk.git
cd mcpelauncher-gtk
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
GDK_BACKEND=wayland ./build/bedrock-gtk
```

## Configuration & Data

| Location | Contents |
|---|---|
| `~/.local/share/mcpelauncher/` | Shared game data (`versions/`, `mods/`, `apks/`, `profiles/`, `games/com.mojang/`) |
| `~/.config/bedrock-gtk/settings.json` | Launcher UI preferences (theme, icon pack, hero artwork, modes) |
| `~/.config/bedrock-gtk/google_account.json` | Saved Google Play session |
| `~/.cache/bedrock-gtk/` | Cached drop artwork, mod icons, news thumbnails, and downloads |

## Project layout

```
mcpelauncher-gtk/
├── CMakeLists.txt                       CMake + CPack (.tar.gz, .deb, .rpm) build
├── flatpak/
│   └── io.github.bedrockgtk.Launcher.yml  Flatpak manifest (org.gnome.Platform 48)
├── data/
│   ├── bedrock-gtk.gresource.xml        Bundled CSS, artwork, logo, and icon packs
│   ├── style.css                        GTK4 / Libadwaita stylesheet
│   ├── iconpacks/                       solar/, plumpy/, iconsax/ (21 white-alpha PNGs each)
│   └── io.github.bedrockgtk.Launcher.*  Desktop entry, AppStream metainfo, app icon
├── src/
│   ├── core/                            PathManager, ConfigStore, ProfileManager, VersionManager,
│   │                                    ModManager, NewsService, HeroArtworkService,
│   │                                    GooglePlayService, GameLauncher
│   └── ui/                              BedrockApp, MainWindow, PlayView, VersionsView,
│                                        ModsView, NewsView, LogView, SettingsView,
│                                        IconManager, ProfileEditDialog, GoogleSignInDialog,
│                                        ToolsDialogs
├── tests/
│   └── test_core.cpp                    Headless unit tests for bedrock-core
└── mcpelauncher-ui-manifest/            Upstream non-Qt C++ backend submodules (v1.8.9)
```

## Credits

Built on the non-Qt C++ backend libraries from [`minecraft-linux/mcpelauncher-ui-manifest`](https://github.com/minecraft-linux/mcpelauncher-ui-manifest) (`file-util`, `axml-parser`, `mcpelauncher-apkinfo`, `mcpelauncher-common`, `mcpelauncher-extract`, `google-play-api`).

Icon packs (adapted from [`zen-material`](https://github.com/caffeinepx/zen-material-theme)):

| Pack | Authors | Upstream |
|---|---|---|
| Solar | mudrhiod; based on the Solar icon set | <https://github.com/mudrhiod/discord-iconpacks>, <https://www.figma.com/community/file/1166831539721848736/> |
| Plumpy (Rosiecord Plumpy) | Rosie, samara and Rairof; based on Icons8 Plumpy | <https://github.com/Rairof/discord-iconpacks>, <https://icons8.com/icons/plumpy> |
| Iconsax (Rosiecord Iconsax) | Rosie and Flower :3; based on Iconsax | <https://github.com/mudrhiod/discord-iconpacks>, <https://iconsax.io/> |

Made with love by Caffeine.

## License

The launcher code is licensed under the [GNU GPL v3](LICENSE).

The icons in `data/iconpacks/` are not covered by that licence. They come from the icon packs credited above (Solar, Rosiecord Plumpy, Rosiecord Iconsax) and remain under their authors' terms.
