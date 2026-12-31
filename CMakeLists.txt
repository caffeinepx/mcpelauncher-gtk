cmake_minimum_required(VERSION 3.20)
project(bedrock-gtk VERSION 1.8.9 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Safeguard against mismatched user-local protoc vs system protobuf (37.1)
if (NOT DEFINED Protobuf_PROTOC_EXECUTABLE AND EXISTS "/usr/bin/protoc")
    set(Protobuf_PROTOC_EXECUTABLE "/usr/bin/protoc" CACHE FILEPATH "System protoc matching system protobuf")
endif()

# Read LAUNCHER_VERSION_COMPAT from upstream manifest (v1.8.9-qt6 => 3)
set(LAUNCHER_VERSION_COMPAT "3")
if (EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/mcpelauncher-ui-manifest/LAUNCHER_VERSION_COMPAT")
    file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/mcpelauncher-ui-manifest/LAUNCHER_VERSION_COMPAT" _compat_lines)
    if (_compat_lines)
        list(GET _compat_lines 0 LAUNCHER_VERSION_COMPAT)
    endif()
endif()

# Reuse ONLY the 6 non-Qt C++ backend submodules from mcpelauncher-ui-manifest
add_subdirectory(mcpelauncher-ui-manifest/file-util)
add_subdirectory(mcpelauncher-ui-manifest/axml-parser)
add_subdirectory(mcpelauncher-ui-manifest/mcpelauncher-apkinfo)
add_subdirectory(mcpelauncher-ui-manifest/mcpelauncher-common)
add_subdirectory(mcpelauncher-ui-manifest/mcpelauncher-extract)
add_subdirectory(mcpelauncher-ui-manifest/google-play-api)

# Native GNOME / GTK4 / Libadwaita / WebKitGTK 6.0 stack (Zero Qt)
find_package(PkgConfig REQUIRED)
pkg_check_modules(GTK4 REQUIRED IMPORTED_TARGET gtk4)
pkg_check_modules(LIBADWAITA REQUIRED IMPORTED_TARGET libadwaita-1)
pkg_check_modules(WEBKITGTK REQUIRED IMPORTED_TARGET webkitgtk-6.0)
pkg_check_modules(JSONGLIB REQUIRED IMPORTED_TARGET json-glib-1.0)
pkg_check_modules(LIBSOUP REQUIRED IMPORTED_TARGET libsoup-3.0)
pkg_check_modules(GIO REQUIRED IMPORTED_TARGET gio-2.0)

find_program(GLIB_COMPILE_RESOURCES glib-compile-resources REQUIRED)

set(GRESOURCE_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated")
file(MAKE_DIRECTORY "${GRESOURCE_DIR}")
set(GRESOURCE_C "${GRESOURCE_DIR}/bedrock-gtk-resources.c")
set(GRESOURCE_H "${GRESOURCE_DIR}/bedrock-gtk-resources.h")

file(GLOB ICONPACK_FILES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/data/iconpacks/*/*.png")

add_custom_command(
    OUTPUT "${GRESOURCE_C}" "${GRESOURCE_H}"
    COMMAND "${GLIB_COMPILE_RESOURCES}"
        --sourcedir "${CMAKE_CURRENT_SOURCE_DIR}/data"
        --target "${GRESOURCE_C}"
        --generate-source
        "${CMAKE_CURRENT_SOURCE_DIR}/data/bedrock-gtk.gresource.xml"
    COMMAND "${GLIB_COMPILE_RESOURCES}"
        --sourcedir "${CMAKE_CURRENT_SOURCE_DIR}/data"
        --target "${GRESOURCE_H}"
        --generate-header
        "${CMAKE_CURRENT_SOURCE_DIR}/data/bedrock-gtk.gresource.xml"
    DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/data/bedrock-gtk.gresource.xml"
        "${CMAKE_CURRENT_SOURCE_DIR}/data/style.css"
        "${CMAKE_CURRENT_SOURCE_DIR}/data/hero-banner.jpg"
        "${CMAKE_CURRENT_SOURCE_DIR}/data/minecraft.svg"
        "${CMAKE_CURRENT_SOURCE_DIR}/data/icons/io.github.bedrockgtk.Launcher.svg"
        ${ICONPACK_FILES}
    COMMENT "Compiling Bedrock GTK GResources"
    VERBATIM
)

# Core backend library (headlessly testable)
add_library(bedrock-core STATIC
    src/core/PathManager.cpp
    src/core/ConfigStore.cpp
    src/core/ProfileManager.cpp
    src/core/VersionManager.cpp
    src/core/ModManager.cpp
    src/core/NewsService.cpp
    src/core/HeroArtworkService.cpp
    src/core/GooglePlayService.cpp
    src/core/GameLauncher.cpp
)
target_include_directories(bedrock-core PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
)
target_compile_definitions(bedrock-core PUBLIC
    BEDROCK_GTK_VERSION="${PROJECT_VERSION}"
    LAUNCHER_VERSION_COMPAT="${LAUNCHER_VERSION_COMPAT}"
)
target_link_libraries(bedrock-core PUBLIC
    file-util
    axml_parser
    mcpelauncher-apkinfo
    mcpelauncher-common
    mcpelauncher-extract-lib
    gplayapi
    PkgConfig::JSONGLIB
    PkgConfig::LIBSOUP
    PkgConfig::GIO
)

# Main GTK4 / Libadwaita GUI executable
add_executable(bedrock-gtk
    src/main.cpp
    src/ui/BedrockApp.cpp
    src/ui/IconManager.cpp
    src/ui/MainWindow.cpp
    src/ui/PlayView.cpp
    src/ui/VersionsView.cpp
    src/ui/ModsView.cpp
    src/ui/NewsView.cpp
    src/ui/LogView.cpp
    src/ui/SettingsView.cpp
    src/ui/ProfileEditDialog.cpp
    src/ui/GoogleSignInDialog.cpp
    src/ui/GoogleCredentialsPrompt.cpp
    src/ui/ToolsDialogs.cpp
    "${GRESOURCE_C}"
    "${GRESOURCE_H}"
)
target_include_directories(bedrock-gtk PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${GRESOURCE_DIR}"
)
target_link_libraries(bedrock-gtk PRIVATE
    bedrock-core
    PkgConfig::GTK4
    PkgConfig::LIBADWAITA
    PkgConfig::WEBKITGTK
)

# Unit tests
enable_testing()
add_executable(bedrock-tests
    tests/test_core.cpp
)
target_link_libraries(bedrock-tests PRIVATE bedrock-core)
add_test(NAME bedrock-core-tests COMMAND bedrock-tests)

# Install rules
include(GNUInstallDirs)
install(TARGETS bedrock-gtk RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES data/io.github.bedrockgtk.Launcher.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES data/icons/io.github.bedrockgtk.Launcher.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
install(FILES data/io.github.bedrockgtk.Launcher.metainfo.xml DESTINATION ${CMAKE_INSTALL_DATADIR}/metainfo)

# Packaging (CPack: .tar.gz, .deb, .rpm)
set(CPACK_PACKAGE_NAME "mcpelauncher-gtk")
set(CPACK_PACKAGE_VENDOR "Caffeine")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Native GNOME GTK4 / Libadwaita launcher UI for Minecraft: Bedrock Edition on Linux")
set(CPACK_PACKAGE_HOMEPAGE_URL "https://github.com/caffeinepx/mcpelauncher-gtk")
set(CPACK_PACKAGE_CONTACT "Caffeine <caffeinepyroxene@gmail.com>")
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
set(CPACK_PACKAGE_FILE_NAME "${CPACK_PACKAGE_NAME}-${PROJECT_VERSION}-linux-${CMAKE_SYSTEM_PROCESSOR}")

# Debian (.deb)
set(CPACK_DEBIAN_PACKAGE_NAME "mcpelauncher-gtk")
set(CPACK_DEBIAN_PACKAGE_MAINTAINER "Caffeine <caffeinepyroxene@gmail.com>")
set(CPACK_DEBIAN_PACKAGE_SECTION "games")
set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
set(CPACK_DEBIAN_FILE_NAME "${CPACK_PACKAGE_NAME}_${PROJECT_VERSION}_amd64.deb")

# RPM (.rpm)
set(CPACK_RPM_PACKAGE_NAME "mcpelauncher-gtk")
set(CPACK_RPM_PACKAGE_LICENSE "GPL-3.0-or-later")
set(CPACK_RPM_PACKAGE_GROUP "Amusements/Games")
set(CPACK_RPM_PACKAGE_AUTOREQPROV ON)
set(CPACK_RPM_EXCLUDE_FROM_AUTO_FILELIST_ADDITION
    /usr/share/applications
    /usr/share/metainfo
    /usr/share/icons
    /usr/share/icons/hicolor
    /usr/share/icons/hicolor/scalable
    /usr/share/icons/hicolor/scalable/apps)
set(CPACK_RPM_FILE_NAME "${CPACK_PACKAGE_NAME}-${PROJECT_VERSION}-1.${CMAKE_SYSTEM_PROCESSOR}.rpm")

include(CPack)
