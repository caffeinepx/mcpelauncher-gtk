#include "ui/MainWindow.hpp"

#include "ui/AvatarHelper.hpp"
#include "ui/GoogleSignInDialog.hpp"
#include "ui/IconManager.hpp"
#include "ui/LogView.hpp"
#include "ui/ModsView.hpp"
#include "ui/NewsView.hpp"
#include "ui/PlayView.hpp"
#include "ui/ProfileEditDialog.hpp"
#include "ui/SettingsView.hpp"
#include "ui/VersionsView.hpp"

namespace bedrock {

MainWindow::MainWindow(AdwApplication* app, AppContext& ctx) : m_ctx(ctx) {
    m_window = ADW_APPLICATION_WINDOW(adw_application_window_new(GTK_APPLICATION(app)));
    gtk_window_set_title(GTK_WINDOW(m_window), "Bedrock Launcher");
    gtk_window_set_default_size(GTK_WINDOW(m_window), 1080, 680);
    gtk_widget_set_size_request(GTK_WIDGET(m_window), 860, 560);
    gtk_widget_add_css_class(GTK_WIDGET(m_window), "bedrock-window");

    IconManager::instance().setPack(m_ctx.config.config().iconPack);

    // Wire context callbacks
    m_ctx.navigateTo = [this](const std::string& p) { navigateTo(p); };
    m_ctx.showToast = [this](const std::string& msg) { showToast(msg); };
    m_ctx.refreshAll = [this]() { refreshAll(); };
    m_ctx.triggerImportApk = [this]() { triggerImportApkDialog(); };
    m_ctx.showAboutDialog = [this]() { showAboutDialog(); };
    m_ctx.openFolder = [this](const std::string& path) { openFolderPath(path); };
    m_ctx.openProfileEditor = [this](const Profile* profileToEdit, bool isNew) {
        ProfileEditDialog::present(GTK_WIDGET(m_window), m_ctx, profileToEdit, isNew,
                                   [this]() { refreshAll(); });
    };
    m_ctx.openGoogleSignIn = [this]() {
        GoogleSignInDialog::present(GTK_WIDGET(m_window), m_ctx, [this]() {
            refreshAccountAvatar();
            refreshAll();
        });
    };

    // Native AdwNavigationSplitView so Libadwaita & system GTK4 themes paint
    // .sidebar-pane and .content-pane identically to GNOME Usage / Settings
    m_splitView = ADW_NAVIGATION_SPLIT_VIEW(adw_navigation_split_view_new());
    adw_navigation_split_view_set_collapsed(m_splitView, FALSE);
    adw_navigation_split_view_set_min_sidebar_width(m_splitView, 64.0);
    adw_navigation_split_view_set_max_sidebar_width(m_splitView, 64.0);
    adw_navigation_split_view_set_sidebar_width_fraction(m_splitView, 0.0);

    m_toastOverlay = ADW_TOAST_OVERLAY(adw_toast_overlay_new());
    gtk_widget_set_hexpand(GTK_WIDGET(m_toastOverlay), TRUE);
    gtk_widget_set_vexpand(GTK_WIDGET(m_toastOverlay), TRUE);

    m_stack = GTK_STACK(gtk_stack_new());
    gtk_stack_set_transition_type(m_stack, GTK_STACK_TRANSITION_TYPE_CROSSFADE);
    gtk_stack_set_transition_duration(m_stack, 140);

    m_playView = std::make_unique<PlayView>(m_ctx);
    m_versionsView = std::make_unique<VersionsView>(m_ctx);
    m_modsView = std::make_unique<ModsView>(m_ctx);
    m_newsView = std::make_unique<NewsView>(m_ctx);
    m_logView = std::make_unique<LogView>(m_ctx);
    m_settingsView = std::make_unique<SettingsView>(m_ctx);

    gtk_stack_add_named(m_stack, m_playView->widget(), "play");
    gtk_stack_add_named(m_stack, m_versionsView->widget(), "versions");
    gtk_stack_add_named(m_stack, m_modsView->widget(), "mods");
    gtk_stack_add_named(m_stack, m_newsView->widget(), "news");
    gtk_stack_add_named(m_stack, m_logView->widget(), "log");
    gtk_stack_add_named(m_stack, m_settingsView->widget(), "settings");

    adw_toast_overlay_set_child(m_toastOverlay, GTK_WIDGET(m_stack));

    AdwNavigationPage* sidebarPage = adw_navigation_page_new(buildIconRail(), "Navigation");
    AdwNavigationPage* contentPage = adw_navigation_page_new(GTK_WIDGET(m_toastOverlay), "Bedrock Launcher");
    adw_navigation_split_view_set_sidebar(m_splitView, sidebarPage);
    adw_navigation_split_view_set_content(m_splitView, contentPage);
    adw_application_window_set_content(m_window, GTK_WIDGET(m_splitView));

    // Wire game launcher callbacks
    m_ctx.launcher.setLogCallback([this](const std::string& line) {
        m_logView->appendLine(line);
    });
    m_ctx.launcher.setStateCallback([this](bool running, int exitCode) {
        m_playView->refresh();
        m_logView->setRunningState(running, exitCode);
        if (!running && exitCode != 0) {
            showToast("Minecraft exited with code " + std::to_string(exitCode) + " — check Game Log");
        }
    });

    navigateTo("play");
    applyThemeClass();
    refreshAccountAvatar();
    refreshAll();
}

MainWindow::~MainWindow() = default;

void MainWindow::present() {
    gtk_window_present(GTK_WINDOW(m_window));
}

GtkWidget* MainWindow::makeRailButton(const std::string& pageId,
                                      const char* iconName,
                                      const char* tooltip) {
    GtkWidget* btn = IconManager::instance().makeButton(iconName, 20);
    gtk_widget_add_css_class(btn, "rail-btn");
    gtk_widget_set_halign(btn, GTK_ALIGN_CENTER);
    gtk_widget_set_size_request(btn, 42, 42);
    gtk_widget_set_tooltip_text(btn, tooltip);

    auto* idCopy = new std::string(pageId);
    g_object_set_data_full(G_OBJECT(btn), "page-id", idCopy,
                           [](gpointer p) { delete static_cast<std::string*>(p); });
    g_signal_connect(btn, "clicked", G_CALLBACK(+[](GtkButton* b, gpointer data) {
        auto* self = static_cast<MainWindow*>(data);
        auto* id = static_cast<std::string*>(g_object_get_data(G_OBJECT(b), "page-id"));
        if (id) self->navigateTo(*id);
    }), this);

    m_railButtons[pageId] = btn;
    return btn;
}

GtkWidget* MainWindow::buildIconRail() {
    GtkWidget* rail = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_widget_add_css_class(rail, "icon-rail");

    // Top voxel cube logo
    GtkWidget* logo = gtk_image_new_from_resource(
        "/io/github/bedrockgtk/Launcher/icons/io.github.bedrockgtk.Launcher.svg");
    gtk_image_set_pixel_size(GTK_IMAGE(logo), 34);
    gtk_widget_add_css_class(logo, "rail-logo");
    gtk_widget_set_halign(logo, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(rail), logo);

    // Primary navigation items
    gtk_box_append(GTK_BOX(rail), makeRailButton("play", "play", "Play"));
    gtk_box_append(GTK_BOX(rail), makeRailButton("versions", "download", "Versions"));
    gtk_box_append(GTK_BOX(rail), makeRailButton("mods", "extensions", "Mods"));
    gtk_box_append(GTK_BOX(rail), makeRailButton("news", "news", "News"));
    gtk_box_append(GTK_BOX(rail), makeRailButton("log", "terminal", "Game Log"));

    // Flexible spacer
    GtkWidget* spacer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_vexpand(spacer, TRUE);
    gtk_box_append(GTK_BOX(rail), spacer);

    // Optional red-themed Quit button (ABOVE Settings, toggleable in Settings)
    m_quitBtn = IconManager::instance().makeButton("quit", 20);
    gtk_widget_add_css_class(m_quitBtn, "rail-btn");
    gtk_widget_add_css_class(m_quitBtn, "rail-btn-quit");
    gtk_widget_set_halign(m_quitBtn, GTK_ALIGN_CENTER);
    gtk_widget_set_size_request(m_quitBtn, 42, 42);
    gtk_widget_set_tooltip_text(m_quitBtn, "Quit");
    g_signal_connect(m_quitBtn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer data) {
        auto* self = static_cast<MainWindow*>(data);
        if (GtkApplication* app = gtk_window_get_application(GTK_WINDOW(self->m_window))) {
            g_application_quit(G_APPLICATION(app));
        }
    }), this);
    gtk_box_append(GTK_BOX(rail), m_quitBtn);

    // Settings button (ABOVE Profile)
    gtk_box_append(GTK_BOX(rail), makeRailButton("settings", "settings", "Settings (Ctrl+,)"));

    // Showcase profile avatar (non-clickable, AT THE VERY BOTTOM)
    m_accountAvatar = ADW_AVATAR(adw_avatar_new(34, "Account", TRUE));
    gtk_widget_set_halign(GTK_WIDGET(m_accountAvatar), GTK_ALIGN_CENTER);
    gtk_widget_set_margin_top(GTK_WIDGET(m_accountAvatar), 4);
    gtk_box_append(GTK_BOX(rail), GTK_WIDGET(m_accountAvatar));

    return rail;
}

void MainWindow::updateRailActiveState(const std::string& activePage) {
    for (auto& [id, btn] : m_railButtons) {
        bool isActive = (id == activePage);
        if (isActive) gtk_widget_add_css_class(btn, "active");
        else gtk_widget_remove_css_class(btn, "active");
    }
}

void MainWindow::navigateTo(const std::string& pageName) {
    gtk_stack_set_visible_child_name(m_stack, pageName.c_str());
    updateRailActiveState(pageName);
    if (pageName == "settings") {
        m_settingsView->refresh();
    } else if (pageName == "versions") {
        m_versionsView->refresh();
    } else if (pageName == "mods") {
        m_modsView->refresh();
    }
}

void MainWindow::showToast(const std::string& message) {
    AdwToast* toast = adw_toast_new(message.c_str());
    adw_toast_set_timeout(toast, 4);
    adw_toast_overlay_add_toast(m_toastOverlay, toast);
}

void MainWindow::refreshAccountAvatar() {
    if (m_ctx.googlePlay.isSignedIn()) {
        applyUserAvatar(m_accountAvatar, m_ctx.paths, m_ctx.googlePlay.account().email);
    } else {
        const char* user = std::getenv("USER");
        std::string display = (user && *user) ? user : "Account";
        applyUserAvatar(m_accountAvatar, m_ctx.paths, display);
    }
}

void MainWindow::applyThemeClass() {
    const auto& cfg = m_ctx.config.config();
    if (cfg.uiTheme == "minecraft") {
        gtk_widget_add_css_class(GTK_WIDGET(m_window), "theme-minecraft");
    } else {
        gtk_widget_remove_css_class(GTK_WIDGET(m_window), "theme-minecraft");
    }
    IconManager::instance().setPack(cfg.iconPack);
    if (m_quitBtn) {
        gtk_widget_set_visible(m_quitBtn, cfg.showSidebarExitButton ? TRUE : FALSE);
    }
    m_ctx.googlePlay.setMode(cfg.chromeOSMode, cfg.trialMode, cfg.keepApks);
}

void MainWindow::refreshAll() {
    applyThemeClass();
    m_playView->refresh();
    m_versionsView->refresh();
    m_modsView->refresh();
    m_settingsView->refresh();
    refreshAccountAvatar();
}

void MainWindow::triggerImportApkDialog() {
    GtkFileDialog* dialog = gtk_file_dialog_new();
    gtk_file_dialog_set_title(dialog, "Import Minecraft APK / Split APKs");

    GtkFileFilter* filter = gtk_file_filter_new();
    gtk_file_filter_set_name(filter, "Android Packages (*.apk, *.apkm, *.zip)");
    gtk_file_filter_add_pattern(filter, "*.apk");
    gtk_file_filter_add_pattern(filter, "*.apkm");
    gtk_file_filter_add_pattern(filter, "*.zip");
    GListStore* filters = g_list_store_new(GTK_TYPE_FILE_FILTER);
    g_list_store_append(filters, filter);
    gtk_file_dialog_set_filters(dialog, G_LIST_MODEL(filters));
    g_object_unref(filter);
    g_object_unref(filters);

    gtk_file_dialog_open_multiple(
        dialog, GTK_WINDOW(m_window), nullptr,
        [](GObject* src, GAsyncResult* res, gpointer data) {
            auto* self = static_cast<MainWindow*>(data);
            GError* err = nullptr;
            GListModel* files = gtk_file_dialog_open_multiple_finish(GTK_FILE_DIALOG(src), res, &err);
            if (err || !files) {
                if (err) g_error_free(err);
                return;
            }
            std::vector<std::string> paths;
            guint n = g_list_model_get_n_items(files);
            for (guint i = 0; i < n; ++i) {
                GFile* f = G_FILE(g_list_model_get_item(files, i));
                if (f) {
                    if (char* p = g_file_get_path(f)) {
                        paths.emplace_back(p);
                        g_free(p);
                    }
                    g_object_unref(f);
                }
            }
            g_object_unref(files);

            if (paths.empty()) return;
            self->m_playView->setProgressState(true, 0.05, "Preparing APK import...");
            self->m_ctx.versions.importApksAsync(
                std::move(paths),
                [self](double frac, const std::string& st) {
                    self->m_playView->setProgressState(true, frac, st);
                },
                [self](bool ok, const std::string& msg) {
                    self->m_playView->setProgressState(false, 0.0, "");
                    self->refreshAll();
                    self->showToast(msg);
                    if (!ok) self->navigateTo("versions");
                });
        },
        this);
    g_object_unref(dialog);
}

void MainWindow::openFolderPath(const std::string& path) {
    GFile* f = g_file_new_for_path(path.c_str());
    GtkFileLauncher* launcher = gtk_file_launcher_new(f);
    gtk_file_launcher_launch(launcher, GTK_WINDOW(m_window), nullptr, nullptr, nullptr);
    g_object_unref(launcher);
    g_object_unref(f);
}

void MainWindow::showAboutDialog() {
    AdwAboutDialog* about = ADW_ABOUT_DIALOG(adw_about_dialog_new());
    adw_about_dialog_set_application_name(about, "Bedrock Launcher");
    adw_about_dialog_set_application_icon(about, "io.github.bedrockgtk.Launcher");
    adw_about_dialog_set_version(about, BEDROCK_GTK_VERSION " (GTK4/Libadwaita)");
    adw_about_dialog_set_comments(about,
        "Native Wayland GNOME GTK4 / Libadwaita launcher for Minecraft: Bedrock Edition on Linux, "
        "built on mcpelauncher-ui-manifest v1.8.9+ without Qt6.");
    adw_about_dialog_set_website(about, "https://minecraft-linux.github.io");
    adw_about_dialog_set_license_type(about, GTK_LICENSE_GPL_3_0);
    adw_dialog_present(ADW_DIALOG(about), GTK_WIDGET(m_window));
}

} // namespace bedrock
