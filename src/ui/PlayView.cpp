#include "ui/PlayView.hpp"

#include "ui/IconManager.hpp"
#include <algorithm>
#include <cstdlib>

namespace bedrock {

PlayView::PlayView(AppContext& ctx) : m_ctx(ctx) {
    m_root = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_hexpand(m_root, TRUE);
    gtk_widget_set_vexpand(m_root, TRUE);

    // =========================================================================
    // Full-Bleed Hero Showcase + Seamless Fading Bottom Dock
    // =========================================================================
    m_heroOverlay = gtk_overlay_new();
    gtk_widget_add_css_class(m_heroOverlay, "hero-card");
    gtk_widget_set_hexpand(m_heroOverlay, TRUE);
    gtk_widget_set_vexpand(m_heroOverlay, TRUE);

    m_heroPic = gtk_picture_new();
    gtk_picture_set_content_fit(GTK_PICTURE(m_heroPic), GTK_CONTENT_FIT_COVER);
    gtk_widget_set_hexpand(m_heroPic, TRUE);
    gtk_widget_set_vexpand(m_heroPic, TRUE);
    gtk_overlay_set_child(GTK_OVERLAY(m_heroOverlay), m_heroPic);

    m_heroScrim = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_add_css_class(m_heroScrim, "hero-scrim");
    gtk_widget_set_hexpand(m_heroScrim, TRUE);
    gtk_widget_set_vexpand(m_heroScrim, TRUE);
    gtk_widget_set_can_target(m_heroScrim, FALSE);
    gtk_overlay_add_overlay(GTK_OVERLAY(m_heroOverlay), m_heroScrim);

    // Customizable minecraft.svg logo overlay directly on top of the artwork
    m_brandLogoClamp = ADW_CLAMP(adw_clamp_new());
    gtk_widget_set_can_target(GTK_WIDGET(m_brandLogoClamp), FALSE);

    m_brandLogoPic = gtk_picture_new();
    gtk_picture_set_can_shrink(GTK_PICTURE(m_brandLogoPic), TRUE);
    gtk_picture_set_content_fit(GTK_PICTURE(m_brandLogoPic), GTK_CONTENT_FIT_CONTAIN);
    gtk_widget_set_can_target(m_brandLogoPic, FALSE);
    adw_clamp_set_child(m_brandLogoClamp, m_brandLogoPic);
    gtk_overlay_add_overlay(GTK_OVERLAY(m_heroOverlay), GTK_WIDGET(m_brandLogoClamp));

    // Foreground interactive layer (top controls + bottom dock)
    GtkWidget* heroFg = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_hexpand(heroFg, TRUE);
    gtk_widget_set_vexpand(heroFg, TRUE);

    // Top draggable header bar (primary menu + native window controls)
    GtkWidget* dragHandle = gtk_window_handle_new();
    GtkWidget* topBar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_margin_top(topBar, 14);
    gtk_widget_set_margin_start(topBar, 20);
    gtk_widget_set_margin_end(topBar, 16);

    GtkWidget* topSpacer = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_set_hexpand(topSpacer, TRUE);
    gtk_box_append(GTK_BOX(topBar), topSpacer);

    GMenu* menu = g_menu_new();
    g_menu_append(menu, "Import APK…", "app.import-apk");
    g_menu_append(menu, "Open Data Folder", "app.open-data-folder");
    GMenu* sec = g_menu_new();
    g_menu_append(sec, "Preferences", "app.preferences");
    g_menu_append(sec, "About Bedrock Launcher", "app.about");
    g_menu_append_section(menu, nullptr, G_MENU_MODEL(sec));
    g_object_unref(sec);

    GtkWidget* menuBtn = gtk_menu_button_new();
    IconManager::instance().setMenuButtonIcon(GTK_MENU_BUTTON(menuBtn), "more", 18);
    gtk_menu_button_set_menu_model(GTK_MENU_BUTTON(menuBtn), G_MENU_MODEL(menu));
    gtk_menu_button_set_primary(GTK_MENU_BUTTON(menuBtn), TRUE);
    gtk_widget_add_css_class(menuBtn, "hero-menu-btn");
    g_object_unref(menu);
    gtk_box_append(GTK_BOX(topBar), menuBtn);

    gtk_box_append(GTK_BOX(topBar), gtk_window_controls_new(GTK_PACK_END));
    gtk_window_handle_set_child(GTK_WINDOW_HANDLE(dragHandle), topBar);
    gtk_box_append(GTK_BOX(heroFg), dragHandle);

    // Flexible middle spacer pushing bottom dock to the bottom
    GtkWidget* midSpacer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_vexpand(midSpacer, TRUE);
    gtk_box_append(GTK_BOX(heroFg), midSpacer);

    // Progress bar (visible only during APK import / Play download)
    m_progressBox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_widget_set_margin_start(m_progressBox, 28);
    gtk_widget_set_margin_end(m_progressBox, 28);
    gtk_widget_set_margin_bottom(m_progressBox, 10);
    m_progressLabel = gtk_label_new("");
    gtk_label_set_xalign(GTK_LABEL(m_progressLabel), 0.0f);
    gtk_widget_add_css_class(m_progressLabel, "hero-subtitle");
    m_progressBar = gtk_progress_bar_new();
    gtk_box_append(GTK_BOX(m_progressBox), m_progressLabel);
    gtk_box_append(GTK_BOX(m_progressBox), m_progressBar);
    gtk_widget_set_visible(m_progressBox, FALSE);
    gtk_box_append(GTK_BOX(heroFg), m_progressBox);

    // =========================================================================
    // Seamless 3-Column Bottom Dock (floating over darkened artwork, no solid bar)
    // Left: [MC Icon] Profile Name / Version (arch) ▾ + Edit
    // Center: Larger raised [▶ Play] button sitting halfway above baseline
    // Right: [Mod Icon] X mods loaded
    // =========================================================================
    GtkWidget* bottomBar = gtk_center_box_new();
    gtk_widget_add_css_class(bottomBar, "play-bottom-bar");

    // LEFT: Profile selector + Edit icon (aligned to bottom baseline)
    GtkWidget* leftCluster = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    gtk_widget_set_valign(leftCluster, GTK_ALIGN_END);
    gtk_widget_set_margin_bottom(leftCluster, 2);

    m_profileMenuBtn = gtk_menu_button_new();
    gtk_widget_add_css_class(m_profileMenuBtn, "profile-mc-btn");

    GtkWidget* profBtnInner = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_valign(profBtnInner, GTK_ALIGN_CENTER);

    GtkWidget* mcIcon = gtk_image_new_from_resource(
        "/io/github/bedrockgtk/Launcher/icons/io.github.bedrockgtk.Launcher.svg");
    gtk_image_set_pixel_size(GTK_IMAGE(mcIcon), 32);
    gtk_box_append(GTK_BOX(profBtnInner), mcIcon);

    GtkWidget* profTextCol = gtk_box_new(GTK_ORIENTATION_VERTICAL, 1);
    gtk_widget_set_valign(profTextCol, GTK_ALIGN_CENTER);
    m_profileNameLabel = gtk_label_new("Default");
    gtk_widget_add_css_class(m_profileNameLabel, "profile-mc-name");
    gtk_label_set_xalign(GTK_LABEL(m_profileNameLabel), 0.0f);
    gtk_label_set_ellipsize(GTK_LABEL(m_profileNameLabel), PANGO_ELLIPSIZE_END);
    gtk_label_set_max_width_chars(GTK_LABEL(m_profileNameLabel), 18);
    m_profileVerLabel = gtk_label_new("No version installed");
    gtk_widget_add_css_class(m_profileVerLabel, "profile-mc-ver");
    gtk_label_set_xalign(GTK_LABEL(m_profileVerLabel), 0.0f);
    gtk_label_set_ellipsize(GTK_LABEL(m_profileVerLabel), PANGO_ELLIPSIZE_END);
    gtk_label_set_max_width_chars(GTK_LABEL(m_profileVerLabel), 22);
    gtk_box_append(GTK_BOX(profTextCol), m_profileNameLabel);
    gtk_box_append(GTK_BOX(profTextCol), m_profileVerLabel);
    gtk_box_append(GTK_BOX(profBtnInner), profTextCol);

    GtkWidget* chevron = IconManager::instance().makeImage("chevron-down", 14);
    gtk_widget_set_margin_start(chevron, 4);
    gtk_box_append(GTK_BOX(profBtnInner), chevron);

    gtk_menu_button_set_child(GTK_MENU_BUTTON(m_profileMenuBtn), profBtnInner);

    m_profilePopoverBox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_widget_set_margin_top(m_profilePopoverBox, 8);
    gtk_widget_set_margin_bottom(m_profilePopoverBox, 8);
    gtk_widget_set_margin_start(m_profilePopoverBox, 8);
    gtk_widget_set_margin_end(m_profilePopoverBox, 8);
    gtk_widget_set_size_request(m_profilePopoverBox, 210, -1);

    GtkWidget* profPopover = gtk_popover_new();
    gtk_popover_set_child(GTK_POPOVER(profPopover), m_profilePopoverBox);
    gtk_menu_button_set_popover(GTK_MENU_BUTTON(m_profileMenuBtn), profPopover);
    gtk_box_append(GTK_BOX(leftCluster), m_profileMenuBtn);

    GtkWidget* editProfileBtn = IconManager::instance().makeButton("rename", 16);
    gtk_widget_add_css_class(editProfileBtn, "flat");
    gtk_widget_set_valign(editProfileBtn, GTK_ALIGN_CENTER);
    gtk_widget_set_tooltip_text(editProfileBtn, "Edit Active Profile");
    g_signal_connect(editProfileBtn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer data) {
        auto* self = static_cast<PlayView*>(data);
        if (self->m_ctx.openProfileEditor) {
            self->m_ctx.openProfileEditor(self->m_ctx.profiles.activeProfile(), false);
        }
    }), this);
    gtk_box_append(GTK_BOX(leftCluster), editProfileBtn);
    gtk_center_box_set_start_widget(GTK_CENTER_BOX(bottomBar), leftCluster);

    // CENTER: Bigger Play button sitting raised halfway above the left/right baseline
    m_launchBtn = gtk_button_new();
    GtkWidget* launchInner = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_widget_set_halign(launchInner, GTK_ALIGN_CENTER);
    m_launchIcon = IconManager::instance().makeImage("play", 18);
    m_launchLabel = gtk_label_new("Play");
    gtk_box_append(GTK_BOX(launchInner), m_launchIcon);
    gtk_box_append(GTK_BOX(launchInner), m_launchLabel);
    gtk_button_set_child(GTK_BUTTON(m_launchBtn), launchInner);
    gtk_widget_add_css_class(m_launchBtn, "launch-btn");
    gtk_widget_add_css_class(m_launchBtn, "suggested-action");
    gtk_widget_set_valign(m_launchBtn, GTK_ALIGN_END);
    gtk_widget_set_margin_bottom(m_launchBtn, 16);
    g_signal_connect(m_launchBtn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer data) {
        static_cast<PlayView*>(data)->onLaunchClicked();
    }), this);
    gtk_center_box_set_center_widget(GTK_CENTER_BOX(bottomBar), m_launchBtn);

    // RIGHT: Mod icon (matching sidebar) + Mods loaded count
    GtkWidget* modsBox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 7);
    gtk_widget_add_css_class(modsBox, "play-mods-box");
    gtk_widget_set_valign(modsBox, GTK_ALIGN_END);
    gtk_widget_set_margin_bottom(modsBox, 12);

    GtkWidget* modsIcon = IconManager::instance().makeImage("extensions", 16);
    m_modsStatusLabel = gtk_label_new("No mods loaded");
    gtk_widget_add_css_class(m_modsStatusLabel, "play-mods-status");
    gtk_box_append(GTK_BOX(modsBox), modsIcon);
    gtk_box_append(GTK_BOX(modsBox), m_modsStatusLabel);
    gtk_center_box_set_end_widget(GTK_CENTER_BOX(bottomBar), modsBox);

    gtk_box_append(GTK_BOX(heroFg), bottomBar);
    gtk_overlay_add_overlay(GTK_OVERLAY(m_heroOverlay), heroFg);
    gtk_box_append(GTK_BOX(m_root), m_heroOverlay);

    // Check at most once per 24h for updated official Minecraft drop artwork
    auto alive = m_alive;
    m_ctx.heroArtwork.checkForUpdateAsync(false, [this, alive](bool updated, const std::string&) {
        if (!*alive || !updated) return;
        m_loadedHeroKey.clear();
        applyHeroBackground();
    });
}

PlayView::~PlayView() {
    *m_alive = false;
}

std::string PlayView::resolveActiveVersionDir(std::string& outDisplayVersion,
                                              std::string& outArch) const {
    const Profile* p = m_ctx.profiles.activeProfile();
    const InstalledVersion* chosen = nullptr;

    if (p) {
        if (p->versionType == VersionType::LockedCode && p->versionCode > 0) {
            chosen = m_ctx.versions.findByCode(p->versionCode);
            if (!chosen && !p->versionDirName.empty()) {
                chosen = m_ctx.versions.findByDirName(p->versionDirName);
            }
            if (!chosen) {
                outDisplayVersion = "Code " + std::to_string(p->versionCode) + " (not installed)";
                outArch = p->arch.empty() ? m_ctx.paths.primaryAbi() : p->arch;
                return "";
            }
        } else if (p->versionType == VersionType::LockedDir && !p->versionDirName.empty()) {
            chosen = m_ctx.versions.findByDirName(p->versionDirName);
            if (!chosen) {
                outDisplayVersion = p->versionDirName + " (not installed)";
                outArch = p->arch.empty() ? m_ctx.paths.primaryAbi() : p->arch;
                return "";
            }
        } else {
            chosen = m_ctx.versions.latestInstalled();
        }
    } else {
        chosen = m_ctx.versions.latestInstalled();
    }

    if (!chosen) {
        outDisplayVersion = "No version installed";
        outArch = m_ctx.paths.primaryAbi();
        return "";
    }

    outDisplayVersion = chosen->versionName;
    outArch = chosen->archs.empty() ? m_ctx.paths.primaryAbi() : chosen->archs.front();
    return chosen->fullPath;
}

void PlayView::rebuildProfileMenu() {
    while (GtkWidget* child = gtk_widget_get_first_child(m_profilePopoverBox)) {
        gtk_box_remove(GTK_BOX(m_profilePopoverBox), child);
    }

    const auto* active = m_ctx.profiles.activeProfile();
    gtk_label_set_text(GTK_LABEL(m_profileNameLabel), active ? active->name.c_str() : "Default");

    for (const auto& p : m_ctx.profiles.profiles()) {
        GtkWidget* item = gtk_button_new_with_label(p.name.c_str());
        gtk_widget_add_css_class(item, "flat");
        gtk_button_set_has_frame(GTK_BUTTON(item), FALSE);
        if (active && p.name == active->name) {
            gtk_widget_add_css_class(item, "bento-link");
        }
        auto* nameCopy = new std::string(p.name);
        g_object_set_data_full(G_OBJECT(item), "prof-name", nameCopy,
                               [](gpointer ptr) { delete static_cast<std::string*>(ptr); });
        g_signal_connect(item, "clicked", G_CALLBACK(+[](GtkButton* b, gpointer data) {
            auto* self = static_cast<PlayView*>(data);
            auto* nm = static_cast<std::string*>(g_object_get_data(G_OBJECT(b), "prof-name"));
            if (nm) {
                self->m_ctx.profiles.setActiveProfile(*nm);
                if (self->m_ctx.refreshAll) self->m_ctx.refreshAll();
            }
            if (GtkWidget* pop = gtk_widget_get_ancestor(GTK_WIDGET(b), GTK_TYPE_POPOVER)) {
                gtk_popover_popdown(GTK_POPOVER(pop));
            }
        }), this);
        gtk_box_append(GTK_BOX(m_profilePopoverBox), item);
    }

    gtk_box_append(GTK_BOX(m_profilePopoverBox), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));

    GtkWidget* addBtn = gtk_button_new_with_label("+ New Profile");
    gtk_widget_add_css_class(addBtn, "flat");
    g_signal_connect(addBtn, "clicked", G_CALLBACK(+[](GtkButton* b, gpointer data) {
        auto* self = static_cast<PlayView*>(data);
        if (GtkWidget* pop = gtk_widget_get_ancestor(GTK_WIDGET(b), GTK_TYPE_POPOVER)) {
            gtk_popover_popdown(GTK_POPOVER(pop));
        }
        if (self->m_ctx.openProfileEditor) self->m_ctx.openProfileEditor(nullptr, true);
    }), this);
    gtk_box_append(GTK_BOX(m_profilePopoverBox), addBtn);
}

void PlayView::applyHeroBackground() {
    const auto& cfg = m_ctx.config.config();
    if (cfg.heroBackgroundMode == "custom" && !cfg.customHeroImagePath.empty()) {
        std::string key = "custom:" + cfg.customHeroImagePath;
        if (m_loadedHeroKey != key) {
            GError* err = nullptr;
            GdkTexture* tex = gdk_texture_new_from_filename(cfg.customHeroImagePath.c_str(), &err);
            if (tex) {
                gtk_picture_set_paintable(GTK_PICTURE(m_heroPic), GDK_PAINTABLE(tex));
                g_object_unref(tex);
                m_loadedHeroKey = key;
                return;
            }
            if (err) g_error_free(err);
        } else {
            return;
        }
    }

    std::string dropPath = m_ctx.heroArtwork.cachedArtworkPath();
    if (!dropPath.empty()) {
        std::string key = "drop:" + dropPath;
        if (m_loadedHeroKey != key) {
            GError* err = nullptr;
            GdkTexture* tex = gdk_texture_new_from_filename(dropPath.c_str(), &err);
            if (tex) {
                gtk_picture_set_paintable(GTK_PICTURE(m_heroPic), GDK_PAINTABLE(tex));
                g_object_unref(tex);
                m_loadedHeroKey = key;
                return;
            }
            if (err) g_error_free(err);
        } else {
            return;
        }
    }

    if (m_loadedHeroKey != "default") {
        GdkTexture* tex = gdk_texture_new_from_resource("/io/github/bedrockgtk/Launcher/hero-banner.jpg");
        if (tex) {
            gtk_picture_set_paintable(GTK_PICTURE(m_heroPic), GDK_PAINTABLE(tex));
            g_object_unref(tex);
            m_loadedHeroKey = "default";
        }
    }
}

void PlayView::applyHeroLogo() {
    const auto& cfg = m_ctx.config.config();
    GtkWidget* holder = GTK_WIDGET(m_brandLogoClamp);
    gtk_widget_set_visible(holder, cfg.showHeroLogo ? TRUE : FALSE);
    if (!cfg.showHeroLogo) return;

    int h = std::clamp(cfg.heroLogoSize, 32, 130);
    int w = static_cast<int>(h * 4.78);

    adw_clamp_set_maximum_size(m_brandLogoClamp, w);
    adw_clamp_set_tightening_threshold(m_brandLogoClamp, w);
    gtk_widget_set_size_request(m_brandLogoPic, -1, h);

    if (m_loadedLogoHeight != h) {
        GError* err = nullptr;
        GdkPixbuf* pb = gdk_pixbuf_new_from_resource_at_scale(
            "/io/github/bedrockgtk/Launcher/minecraft.svg", w, h, TRUE, &err);
        if (pb) {
            GdkTexture* tex = gdk_texture_new_for_pixbuf(pb);
            gtk_picture_set_paintable(GTK_PICTURE(m_brandLogoPic), GDK_PAINTABLE(tex));
            g_object_unref(tex);
            g_object_unref(pb);
            m_loadedLogoHeight = h;
        } else {
            if (err) g_error_free(err);
            gtk_picture_set_resource(GTK_PICTURE(m_brandLogoPic),
                                     "/io/github/bedrockgtk/Launcher/minecraft.svg");
            m_loadedLogoHeight = h;
        }
    }

    // Reset margins
    gtk_widget_set_margin_top(holder, 0);
    gtk_widget_set_margin_bottom(holder, 0);
    gtk_widget_set_margin_start(holder, 0);
    gtk_widget_set_margin_end(holder, 0);

    const auto& pos = cfg.heroLogoPosition;
    if (pos == "center") {
        gtk_widget_set_halign(holder, GTK_ALIGN_CENTER);
        gtk_widget_set_valign(holder, GTK_ALIGN_CENTER);
        gtk_widget_set_margin_bottom(holder, 40);
    } else if (pos == "top-left") {
        gtk_widget_set_halign(holder, GTK_ALIGN_START);
        gtk_widget_set_valign(holder, GTK_ALIGN_START);
        gtk_widget_set_margin_top(holder, 60);
        gtk_widget_set_margin_start(holder, 28);
    } else if (pos == "top-right") {
        gtk_widget_set_halign(holder, GTK_ALIGN_END);
        gtk_widget_set_valign(holder, GTK_ALIGN_START);
        gtk_widget_set_margin_top(holder, 60);
        gtk_widget_set_margin_end(holder, 28);
    } else if (pos == "bottom-left") {
        gtk_widget_set_halign(holder, GTK_ALIGN_START);
        gtk_widget_set_valign(holder, GTK_ALIGN_END);
        gtk_widget_set_margin_bottom(holder, 94);
        gtk_widget_set_margin_start(holder, 28);
    } else {
        // Default: "top-center" (sits cleanly below the top drag/menu bar)
        gtk_widget_set_halign(holder, GTK_ALIGN_CENTER);
        gtk_widget_set_valign(holder, GTK_ALIGN_START);
        gtk_widget_set_margin_top(holder, 60);
    }
    gtk_widget_queue_resize(holder);
}

void PlayView::refresh() {
    applyHeroBackground();
    applyHeroLogo();

    std::string verName, arch;
    std::string verDir = resolveActiveVersionDir(verName, arch);

    if (!verDir.empty()) {
        std::string sub = verName + " (" + arch + ")";
        gtk_label_set_text(GTK_LABEL(m_profileVerLabel), sub.c_str());
    } else {
        gtk_label_set_text(GTK_LABEL(m_profileVerLabel),
                           verName.empty() ? "No version installed" : verName.c_str());
    }

    if (m_ctx.launcher.isRunning()) {
        IconManager::instance().setImageIcon(GTK_IMAGE(m_launchIcon), "stop", 18);
        gtk_label_set_text(GTK_LABEL(m_launchLabel), "Stop");
        gtk_widget_remove_css_class(m_launchBtn, "suggested-action");
        gtk_widget_add_css_class(m_launchBtn, "destructive-action");
    } else {
        IconManager::instance().setImageIcon(GTK_IMAGE(m_launchIcon), "play", 18);
        gtk_label_set_text(GTK_LABEL(m_launchLabel), "Play");
        gtk_widget_remove_css_class(m_launchBtn, "destructive-action");
        gtk_widget_add_css_class(m_launchBtn, "suggested-action");
    }

    const auto* active = m_ctx.profiles.activeProfile();
    std::size_t modCount = active ? m_ctx.mods.resolveEnabledModDirs(active->mods).size() : 0;
    std::string modsText = (modCount == 0)
                               ? "No mods loaded"
                               : (std::to_string(modCount) + (modCount == 1 ? " mod loaded" : " mods loaded"));
    gtk_label_set_text(GTK_LABEL(m_modsStatusLabel), modsText.c_str());

    rebuildProfileMenu();
}

void PlayView::setProgressState(bool active, double fraction, const std::string& label) {
    gtk_widget_set_visible(m_progressBox, active ? TRUE : FALSE);
    gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(m_progressBar), std::clamp(fraction, 0.0, 1.0));
    gtk_label_set_text(GTK_LABEL(m_progressLabel), label.c_str());
    gtk_widget_set_sensitive(m_launchBtn, active ? FALSE : TRUE);
}

void PlayView::onLaunchClicked() {
    if (m_ctx.launcher.isRunning()) {
        m_ctx.launcher.stop();
        return;
    }

    const Profile* active = m_ctx.profiles.activeProfile();
    if (!active) return;

    std::string verName, arch;
    std::string verDir = resolveActiveVersionDir(verName, arch);
    if (verDir.empty()) {
        if (m_ctx.showToast) {
            m_ctx.showToast("No Minecraft version installed. Import an APK or download from Versions.");
        }
        if (m_ctx.navigateTo) m_ctx.navigateTo("versions");
        return;
    }

    auto resolvedMods = m_ctx.mods.resolveEnabledModDirs(active->mods);
    bool started = m_ctx.launcher.launch(*active, verDir, m_ctx.config.config(), resolvedMods);
    if (started) {
        if (m_ctx.config.config().showGameLogOnLaunch && m_ctx.navigateTo) {
            m_ctx.navigateTo("log");
        }
    } else if (m_ctx.showToast) {
        m_ctx.showToast("Failed to start mcpelauncher-client — check Game Log or Developer Settings.");
    }
}

} // namespace bedrock
