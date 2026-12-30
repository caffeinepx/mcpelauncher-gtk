#include "ui/SettingsView.hpp"

#include "ui/AvatarHelper.hpp"
#include "ui/IconManager.hpp"
#include "ui/ToolsDialogs.hpp"
#include <cstdlib>
#include <filesystem>

namespace bedrock {

namespace {

std::string censorEmail(const std::string&) {
    return "••••••••••••";
}

GtkWidget* wrapInPreferencesScroll(GtkWidget* content) {
    GtkWidget* scrolled = gtk_scrolled_window_new();
    GtkWidget* clamp = adw_clamp_new();
    adw_clamp_set_maximum_size(ADW_CLAMP(clamp), 740);
    gtk_widget_set_margin_top(content, 22);
    gtk_widget_set_margin_bottom(content, 28);
    gtk_widget_set_margin_start(content, 20);
    gtk_widget_set_margin_end(content, 20);
    adw_clamp_set_child(ADW_CLAMP(clamp), content);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scrolled), clamp);
    return scrolled;
}

AdwActionRow* makeDirectoryRow(const char* title, AppContext* ctx) {
    AdwActionRow* row = ADW_ACTION_ROW(adw_action_row_new());
    adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), title);

    GtkWidget* openBtn = IconManager::instance().makeButton("folder", 16);
    gtk_widget_set_valign(openBtn, GTK_ALIGN_CENTER);
    gtk_widget_set_tooltip_text(openBtn, "Open Folder");
    g_object_set_data(G_OBJECT(openBtn), "dir-row", row);
    g_signal_connect(openBtn, "clicked", G_CALLBACK(+[](GtkButton* b, gpointer data) {
        auto* c = static_cast<AppContext*>(data);
        auto* r = static_cast<AdwActionRow*>(g_object_get_data(G_OBJECT(b), "dir-row"));
        auto* pathStr = static_cast<std::string*>(g_object_get_data(G_OBJECT(r), "dir-path"));
        if (c && c->openFolder && pathStr && !pathStr->empty()) {
            std::error_code ec;
            std::filesystem::create_directories(*pathStr, ec);
            c->openFolder(*pathStr);
        }
    }), ctx);
    adw_action_row_add_suffix(row, openBtn);
    return row;
}

void setDirectoryRowPath(AdwActionRow* row, const std::filesystem::path& dir, bool includeSize) {
    std::string p = dir.string();
    auto* copy = new std::string(p);
    g_object_set_data_full(G_OBJECT(row), "dir-path", copy,
                           [](gpointer ptr) { delete static_cast<std::string*>(ptr); });
    if (includeSize) {
        std::string sub = p + "  •  " + PathManager::formatBytes(PathManager::directorySize(dir));
        adw_action_row_set_subtitle(row, sub.c_str());
    } else {
        adw_action_row_set_subtitle(row, p.c_str());
    }
}

} // namespace

SettingsView::SettingsView(AppContext& ctx) : m_ctx(ctx) {
    m_root = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);

    // Inline Settings header with segmented category tabs
    GtkWidget* handle = gtk_window_handle_new();
    GtkWidget* header = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 14);
    gtk_widget_add_css_class(header, "view-header");

    GtkWidget* title = gtk_label_new("Settings");
    gtk_widget_add_css_class(title, "view-title");
    gtk_box_append(GTK_BOX(header), title);

    GtkWidget* tabsBox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 2);
    gtk_widget_add_css_class(tabsBox, "settings-tabs");
    gtk_widget_set_hexpand(tabsBox, TRUE);
    gtk_widget_set_halign(tabsBox, GTK_ALIGN_CENTER);

    m_innerStack = gtk_stack_new();
    gtk_stack_set_transition_type(GTK_STACK(m_innerStack), GTK_STACK_TRANSITION_TYPE_CROSSFADE);
    gtk_stack_set_transition_duration(GTK_STACK(m_innerStack), 120);
    gtk_widget_set_vexpand(m_innerStack, TRUE);

    struct TabDef { const char* id; const char* label; };
    const TabDef tabs[] = {
        {"general", "General"},
        {"versions", "Versions"},
        {"storage", "Storage"},
        {"developer", "Developer"},
        {"about", "About"},
    };

    GtkToggleButton* firstGroup = nullptr;
    for (const auto& t : tabs) {
        GtkWidget* btn = gtk_toggle_button_new_with_label(t.label);
        gtk_widget_add_css_class(btn, "settings-tab-btn");
        if (!firstGroup) {
            firstGroup = GTK_TOGGLE_BUTTON(btn);
            gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(btn), TRUE);
        } else {
            gtk_toggle_button_set_group(GTK_TOGGLE_BUTTON(btn), firstGroup);
        }
        auto* idCopy = new std::string(t.id);
        g_object_set_data_full(G_OBJECT(btn), "tab-id", idCopy,
                               [](gpointer p) { delete static_cast<std::string*>(p); });
        g_signal_connect(btn, "toggled", G_CALLBACK(+[](GtkToggleButton* b, gpointer data) {
            if (!gtk_toggle_button_get_active(b)) return;
            auto* self = static_cast<SettingsView*>(data);
            auto* id = static_cast<std::string*>(g_object_get_data(G_OBJECT(b), "tab-id"));
            if (id) gtk_stack_set_visible_child_name(GTK_STACK(self->m_innerStack), id->c_str());
        }), this);
        gtk_box_append(GTK_BOX(tabsBox), btn);
    }

    gtk_box_append(GTK_BOX(header), tabsBox);
    gtk_box_append(GTK_BOX(header), gtk_window_controls_new(GTK_PACK_END));
    gtk_window_handle_set_child(GTK_WINDOW_HANDLE(handle), header);
    gtk_box_append(GTK_BOX(m_root), handle);

    gtk_stack_add_named(GTK_STACK(m_innerStack), buildGeneralPage(), "general");
    gtk_stack_add_named(GTK_STACK(m_innerStack), buildVersionsPage(), "versions");
    gtk_stack_add_named(GTK_STACK(m_innerStack), buildStoragePage(), "storage");
    gtk_stack_add_named(GTK_STACK(m_innerStack), buildDeveloperPage(), "developer");
    gtk_stack_add_named(GTK_STACK(m_innerStack), buildAboutPage(), "about");

    gtk_box_append(GTK_BOX(m_root), m_innerStack);
    refresh();
}

GtkWidget* SettingsView::buildGeneralPage() {
    GtkWidget* box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 22);

    // 1) Google Play Account group (with Refresh Checkin icon left of Sign Out)
    AdwPreferencesGroup* accGroup = ADW_PREFERENCES_GROUP(adw_preferences_group_new());
    adw_preferences_group_set_title(accGroup, "Google Play Account");

    m_accountRow = ADW_ACTION_ROW(adw_action_row_new());
    adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(m_accountRow), FALSE);
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(m_accountRow), "Not Signed In");
    m_accountAvatar = ADW_AVATAR(adw_avatar_new(38, "Account", TRUE));
    adw_action_row_add_prefix(m_accountRow, GTK_WIDGET(m_accountAvatar));
    g_signal_connect(m_accountRow, "activated", G_CALLBACK(+[](AdwActionRow*, gpointer data) {
        auto* self = static_cast<SettingsView*>(data);
        if (!self->m_ctx.googlePlay.isSignedIn()) return;
        self->m_emailRevealed = !self->m_emailRevealed;
        const std::string& email = self->m_ctx.googlePlay.account().email;
        adw_preferences_row_set_title(
            ADW_PREFERENCES_ROW(self->m_accountRow),
            self->m_emailRevealed ? email.c_str() : censorEmail(email).c_str());
        adw_action_row_set_subtitle(
            self->m_accountRow,
            self->m_emailRevealed ? "Click to hide" : "Click to reveal");
    }), this);

    m_checkinRefreshBtn = IconManager::instance().makeButton("reload", 16);
    gtk_widget_set_valign(m_checkinRefreshBtn, GTK_ALIGN_CENTER);
    gtk_widget_set_tooltip_text(m_checkinRefreshBtn, "Refresh Google Play Checkin");
    g_signal_connect(m_checkinRefreshBtn, "clicked", G_CALLBACK(+[](GtkButton* b, gpointer data) {
        auto* self = static_cast<SettingsView*>(data);
        gtk_widget_set_sensitive(GTK_WIDGET(b), FALSE);
        if (self->m_ctx.showToast) self->m_ctx.showToast("Refreshing Google Play checkin…");
        self->m_ctx.googlePlay.refreshCheckinAsync([self](bool, const std::string& msg) {
            gtk_widget_set_sensitive(self->m_checkinRefreshBtn, self->m_ctx.googlePlay.isSignedIn() ? TRUE : FALSE);
            if (self->m_ctx.showToast) self->m_ctx.showToast(msg);
        });
    }), this);
    adw_action_row_add_suffix(m_accountRow, m_checkinRefreshBtn);

    m_accountBtn = gtk_button_new_with_label("Sign In");
    gtk_widget_set_valign(m_accountBtn, GTK_ALIGN_CENTER);
    gtk_widget_add_css_class(m_accountBtn, "suggested-action");
    g_signal_connect(m_accountBtn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer data) {
        auto* self = static_cast<SettingsView*>(data);
        if (self->m_ctx.googlePlay.isSignedIn()) {
            self->m_emailRevealed = false;
            self->m_ctx.googlePlay.signOut();
            if (self->m_ctx.refreshAll) self->m_ctx.refreshAll();
            if (self->m_ctx.showToast) self->m_ctx.showToast("Signed out of Google Play.");
        } else if (self->m_ctx.openGoogleSignIn) {
            self->m_ctx.openGoogleSignIn();
        }
    }), this);
    adw_action_row_add_suffix(m_accountRow, m_accountBtn);
    adw_preferences_group_add(accGroup, GTK_WIDGET(m_accountRow));
    gtk_box_append(GTK_BOX(box), GTK_WIDGET(accGroup));

    // 2) Appearance group (concise, no clutter subtext on Theme / Play Header Background)
    AdwPreferencesGroup* appGroup = ADW_PREFERENCES_GROUP(adw_preferences_group_new());
    adw_preferences_group_set_title(appGroup, "Appearance");

    m_themeRow = ADW_COMBO_ROW(adw_combo_row_new());
    adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(m_themeRow), FALSE);
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(m_themeRow), "Theme");
    const char* themeItems[] = {"GTK", "Minecraft", nullptr};
    adw_combo_row_set_model(m_themeRow, G_LIST_MODEL(gtk_string_list_new(themeItems)));
    auto onThemeChanged = +[](GObject*, GParamSpec*, gpointer d) {
        auto* s = static_cast<SettingsView*>(d);
        if (s->m_syncing) return;
        guint idx = adw_combo_row_get_selected(s->m_themeRow);
        s->m_ctx.config.config().uiTheme = (idx == 1) ? "minecraft" : "gtk";
        s->m_ctx.config.save();
        if (s->m_ctx.refreshAll) s->m_ctx.refreshAll();
    };
    g_signal_connect(m_themeRow, "notify::selected", G_CALLBACK(onThemeChanged), this);
    adw_preferences_group_add(appGroup, GTK_WIDGET(m_themeRow));

    m_iconPackRow = ADW_COMBO_ROW(adw_combo_row_new());
    adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(m_iconPackRow), FALSE);
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(m_iconPackRow), "Icon Pack");
    const char* packItems[] = {"Solar", "Plumpy", "Iconsax", nullptr};
    adw_combo_row_set_model(m_iconPackRow, G_LIST_MODEL(gtk_string_list_new(packItems)));
    auto onPackChanged = +[](GObject*, GParamSpec*, gpointer d) {
        auto* s = static_cast<SettingsView*>(d);
        if (s->m_syncing) return;
        const char* packKeys[] = {"solar", "plumpy", "iconsax"};
        guint idx = adw_combo_row_get_selected(s->m_iconPackRow);
        if (idx < 3) {
            s->m_ctx.config.config().iconPack = packKeys[idx];
            s->m_ctx.config.save();
            if (s->m_ctx.refreshAll) s->m_ctx.refreshAll();
        }
    };
    g_signal_connect(m_iconPackRow, "notify::selected", G_CALLBACK(onPackChanged), this);
    adw_preferences_group_add(appGroup, GTK_WIDGET(m_iconPackRow));

    m_heroBgRow = ADW_COMBO_ROW(adw_combo_row_new());
    adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(m_heroBgRow), FALSE);
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(m_heroBgRow), "Play Header Background");
    const char* bgItems[] = {"Default", "Custom Image", nullptr};
    adw_combo_row_set_model(m_heroBgRow, G_LIST_MODEL(gtk_string_list_new(bgItems)));
    auto onBgModeChanged = +[](GObject*, GParamSpec*, gpointer d) {
        auto* s = static_cast<SettingsView*>(d);
        if (s->m_syncing) return;
        guint idx = adw_combo_row_get_selected(s->m_heroBgRow);
        s->m_ctx.config.config().heroBackgroundMode = (idx == 1) ? "custom" : "default";
        s->m_ctx.config.save();
        if (s->m_ctx.refreshAll) s->m_ctx.refreshAll();
    };
    g_signal_connect(m_heroBgRow, "notify::selected", G_CALLBACK(onBgModeChanged), this);
    adw_preferences_group_add(appGroup, GTK_WIDGET(m_heroBgRow));

    m_customBgRow = ADW_ACTION_ROW(adw_action_row_new());
    adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(m_customBgRow), FALSE);
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(m_customBgRow), "Custom Background Image");
    adw_action_row_set_subtitle(m_customBgRow, "No image selected");

    GtkWidget* chooseBgBtn = gtk_button_new_with_label("Choose…");
    gtk_widget_set_valign(chooseBgBtn, GTK_ALIGN_CENTER);
    auto onChooseBg = +[](GtkButton*, gpointer d) {
        auto* s = static_cast<SettingsView*>(d);
        GtkFileDialog* dialog = gtk_file_dialog_new();
        gtk_file_dialog_set_title(dialog, "Choose Play Header Background");
        GtkFileFilter* filter = gtk_file_filter_new();
        gtk_file_filter_set_name(filter, "Images (*.png, *.jpg, *.jpeg, *.webp)");
        gtk_file_filter_add_pattern(filter, "*.png");
        gtk_file_filter_add_pattern(filter, "*.jpg");
        gtk_file_filter_add_pattern(filter, "*.jpeg");
        gtk_file_filter_add_pattern(filter, "*.webp");
        GListStore* filters = g_list_store_new(GTK_TYPE_FILE_FILTER);
        g_list_store_append(filters, filter);
        gtk_file_dialog_set_filters(dialog, G_LIST_MODEL(filters));
        g_object_unref(filter);
        g_object_unref(filters);

        GtkWidget* root = GTK_WIDGET(gtk_widget_get_root(s->m_root));
        gtk_file_dialog_open(
            dialog, GTK_IS_WINDOW(root) ? GTK_WINDOW(root) : nullptr, nullptr,
            [](GObject* src, GAsyncResult* res, gpointer data) {
                auto* self = static_cast<SettingsView*>(data);
                GError* err = nullptr;
                GFile* f = gtk_file_dialog_open_finish(GTK_FILE_DIALOG(src), res, &err);
                if (err || !f) {
                    if (err) g_error_free(err);
                    return;
                }
                if (char* p = g_file_get_path(f)) {
                    self->m_ctx.config.config().customHeroImagePath = p;
                    self->m_ctx.config.config().heroBackgroundMode = "custom";
                    self->m_ctx.config.save();
                    g_free(p);
                    if (self->m_ctx.refreshAll) self->m_ctx.refreshAll();
                    if (self->m_ctx.showToast) self->m_ctx.showToast("Updated Play header background.");
                }
                g_object_unref(f);
            },
            s);
        g_object_unref(dialog);
    };
    g_signal_connect(chooseBgBtn, "clicked", G_CALLBACK(onChooseBg), this);
    adw_action_row_add_suffix(m_customBgRow, chooseBgBtn);

    GtkWidget* clearBgBtn = gtk_button_new_with_label("Clear");
    gtk_widget_set_valign(clearBgBtn, GTK_ALIGN_CENTER);
    auto onClearBg = +[](GtkButton*, gpointer d) {
        auto* s = static_cast<SettingsView*>(d);
        s->m_ctx.config.config().customHeroImagePath.clear();
        if (s->m_ctx.config.config().heroBackgroundMode == "custom") {
            s->m_ctx.config.config().heroBackgroundMode = "default";
        }
        s->m_ctx.config.save();
        if (s->m_ctx.refreshAll) s->m_ctx.refreshAll();
    };
    g_signal_connect(clearBgBtn, "clicked", G_CALLBACK(onClearBg), this);
    adw_action_row_add_suffix(m_customBgRow, clearBgBtn);

    adw_preferences_group_add(appGroup, GTK_WIDGET(m_customBgRow));

    m_showLogoRow = ADW_SWITCH_ROW(adw_switch_row_new());
    adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(m_showLogoRow), FALSE);
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(m_showLogoRow), "Show Logo");
    g_signal_connect(m_showLogoRow, "notify::active", G_CALLBACK(+[](GObject*, GParamSpec*, gpointer d) {
        auto* s = static_cast<SettingsView*>(d);
        if (s->m_syncing) return;
        s->m_ctx.config.config().showHeroLogo = adw_switch_row_get_active(s->m_showLogoRow);
        s->m_ctx.config.save();
        if (s->m_ctx.refreshAll) s->m_ctx.refreshAll();
    }), this);
    adw_preferences_group_add(appGroup, GTK_WIDGET(m_showLogoRow));

    AdwActionRow* logoSizeRow = ADW_ACTION_ROW(adw_action_row_new());
    adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(logoSizeRow), FALSE);
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(logoSizeRow), "Logo Size");
    m_logoSizeScale = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 32.0, 130.0, 2.0);
    gtk_scale_set_draw_value(GTK_SCALE(m_logoSizeScale), FALSE);
    gtk_widget_set_size_request(m_logoSizeScale, 180, -1);
    gtk_widget_set_valign(m_logoSizeScale, GTK_ALIGN_CENTER);
    g_signal_connect(m_logoSizeScale, "value-changed", G_CALLBACK(+[](GtkRange* r, gpointer d) {
        auto* s = static_cast<SettingsView*>(d);
        if (s->m_syncing) return;
        s->m_ctx.config.config().heroLogoSize = static_cast<int>(gtk_range_get_value(r));
        s->m_ctx.config.save();
        if (s->m_ctx.refreshAll) s->m_ctx.refreshAll();
    }), this);
    adw_action_row_add_suffix(logoSizeRow, m_logoSizeScale);
    adw_preferences_group_add(appGroup, GTK_WIDGET(logoSizeRow));

    m_logoPosRow = ADW_COMBO_ROW(adw_combo_row_new());
    adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(m_logoPosRow), FALSE);
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(m_logoPosRow), "Logo Position");
    const char* posItems[] = {"Top Center", "Center", "Top Left", "Top Right", "Bottom Left", nullptr};
    adw_combo_row_set_model(m_logoPosRow, G_LIST_MODEL(gtk_string_list_new(posItems)));
    auto onLogoPosChanged = +[](GObject*, GParamSpec*, gpointer d) {
        auto* s = static_cast<SettingsView*>(d);
        if (s->m_syncing) return;
        const char* keys[] = {"top-center", "center", "top-left", "top-right", "bottom-left"};
        guint idx = adw_combo_row_get_selected(s->m_logoPosRow);
        if (idx < 5) {
            s->m_ctx.config.config().heroLogoPosition = keys[idx];
            s->m_ctx.config.save();
            if (s->m_ctx.refreshAll) s->m_ctx.refreshAll();
        }
    };
    g_signal_connect(m_logoPosRow, "notify::selected", G_CALLBACK(onLogoPosChanged), this);
    adw_preferences_group_add(appGroup, GTK_WIDGET(m_logoPosRow));

    gtk_box_append(GTK_BOX(box), GTK_WIDGET(appGroup));

    // 3) Launcher Behavior & Official Modes group
    AdwPreferencesGroup* behGroup = ADW_PREFERENCES_GROUP(adw_preferences_group_new());
    adw_preferences_group_set_title(behGroup, "Launcher");

    m_keepOpenRow = ADW_SWITCH_ROW(adw_switch_row_new());
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(m_keepOpenRow), "Keep Launcher Open");
    g_signal_connect(m_keepOpenRow, "notify::active", G_CALLBACK(+[](GObject*, GParamSpec*, gpointer d) {
        auto* s = static_cast<SettingsView*>(d);
        if (s->m_syncing) return;
        s->m_ctx.config.config().keepLauncherOpen = adw_switch_row_get_active(s->m_keepOpenRow);
        s->m_ctx.config.save();
    }), this);
    adw_preferences_group_add(behGroup, GTK_WIDGET(m_keepOpenRow));

    m_showLogRow = ADW_SWITCH_ROW(adw_switch_row_new());
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(m_showLogRow), "Show Game Log on Launch");
    g_signal_connect(m_showLogRow, "notify::active", G_CALLBACK(+[](GObject*, GParamSpec*, gpointer d) {
        auto* s = static_cast<SettingsView*>(d);
        if (s->m_syncing) return;
        s->m_ctx.config.config().showGameLogOnLaunch = adw_switch_row_get_active(s->m_showLogRow);
        s->m_ctx.config.save();
    }), this);
    adw_preferences_group_add(behGroup, GTK_WIDGET(m_showLogRow));

    m_checkUpdatesRow = ADW_SWITCH_ROW(adw_switch_row_new());
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(m_checkUpdatesRow), "Check for Updates");
    g_signal_connect(m_checkUpdatesRow, "notify::active", G_CALLBACK(+[](GObject*, GParamSpec*, gpointer d) {
        auto* s = static_cast<SettingsView*>(d);
        if (s->m_syncing) return;
        s->m_ctx.config.config().checkForUpdates = adw_switch_row_get_active(s->m_checkUpdatesRow);
        s->m_ctx.config.save();
    }), this);
    adw_preferences_group_add(behGroup, GTK_WIDGET(m_checkUpdatesRow));

    m_showExitBtnRow = ADW_SWITCH_ROW(adw_switch_row_new());
    adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(m_showExitBtnRow), FALSE);
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(m_showExitBtnRow), "Show Exit Button in Sidebar");
    g_signal_connect(m_showExitBtnRow, "notify::active", G_CALLBACK(+[](GObject*, GParamSpec*, gpointer d) {
        auto* s = static_cast<SettingsView*>(d);
        if (s->m_syncing) return;
        s->m_ctx.config.config().showSidebarExitButton = adw_switch_row_get_active(s->m_showExitBtnRow);
        s->m_ctx.config.save();
        if (s->m_ctx.refreshAll) s->m_ctx.refreshAll();
    }), this);
    adw_preferences_group_add(behGroup, GTK_WIDGET(m_showExitBtnRow));

    m_chromeOSRow = ADW_SWITCH_ROW(adw_switch_row_new());
    adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(m_chromeOSRow), FALSE);
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(m_chromeOSRow), "ChromeOS Mode");
    g_signal_connect(m_chromeOSRow, "notify::active", G_CALLBACK(+[](GObject*, GParamSpec*, gpointer d) {
        auto* s = static_cast<SettingsView*>(d);
        if (s->m_syncing) return;
        s->m_ctx.config.config().chromeOSMode = adw_switch_row_get_active(s->m_chromeOSRow);
        s->m_ctx.config.save();
        if (s->m_ctx.refreshAll) s->m_ctx.refreshAll();
    }), this);
    adw_preferences_group_add(behGroup, GTK_WIDGET(m_chromeOSRow));

    m_trialModeRow = ADW_SWITCH_ROW(adw_switch_row_new());
    adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(m_trialModeRow), FALSE);
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(m_trialModeRow), "Trial Mode (implies ChromeOS Mode)");
    g_signal_connect(m_trialModeRow, "notify::active", G_CALLBACK(+[](GObject*, GParamSpec*, gpointer d) {
        auto* s = static_cast<SettingsView*>(d);
        if (s->m_syncing) return;
        bool on = adw_switch_row_get_active(s->m_trialModeRow);
        s->m_ctx.config.config().trialMode = on;
        if (on) s->m_ctx.config.config().chromeOSMode = true;
        s->m_ctx.config.save();
        if (s->m_ctx.refreshAll) s->m_ctx.refreshAll();
    }), this);
    adw_preferences_group_add(behGroup, GTK_WIDGET(m_trialModeRow));

    m_keepApksRow = ADW_SWITCH_ROW(adw_switch_row_new());
    adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(m_keepApksRow), FALSE);
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(m_keepApksRow), "Keep APKs in <GameData>/apks");
    g_signal_connect(m_keepApksRow, "notify::active", G_CALLBACK(+[](GObject*, GParamSpec*, gpointer d) {
        auto* s = static_cast<SettingsView*>(d);
        if (s->m_syncing) return;
        s->m_ctx.config.config().keepApks = adw_switch_row_get_active(s->m_keepApksRow);
        s->m_ctx.config.save();
        if (s->m_ctx.refreshAll) s->m_ctx.refreshAll();
    }), this);
    adw_preferences_group_add(behGroup, GTK_WIDGET(m_keepApksRow));

    gtk_box_append(GTK_BOX(box), GTK_WIDGET(behGroup));

    // 4) Tools group (Troubleshooter + Gamepad Tool)
    AdwPreferencesGroup* toolsGroup = ADW_PREFERENCES_GROUP(adw_preferences_group_new());
    adw_preferences_group_set_title(toolsGroup, "Tools");

    AdwActionRow* troubleRow = ADW_ACTION_ROW(adw_action_row_new());
    adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(troubleRow), FALSE);
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(troubleRow), "Troubleshooter");
    GtkWidget* runTroubleBtn = gtk_button_new_with_label("Run");
    gtk_widget_set_valign(runTroubleBtn, GTK_ALIGN_CENTER);
    g_signal_connect(runTroubleBtn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer d) {
        auto* s = static_cast<SettingsView*>(d);
        TroubleshooterDialog::present(GTK_WIDGET(gtk_widget_get_root(s->m_root)), s->m_ctx);
    }), this);
    adw_action_row_add_suffix(troubleRow, runTroubleBtn);
    adw_preferences_group_add(toolsGroup, GTK_WIDGET(troubleRow));

    AdwActionRow* gpRow = ADW_ACTION_ROW(adw_action_row_new());
    adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(gpRow), FALSE);
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(gpRow), "Gamepad Tool");
    GtkWidget* openGpBtn = gtk_button_new_with_label("Open");
    gtk_widget_set_valign(openGpBtn, GTK_ALIGN_CENTER);
    g_signal_connect(openGpBtn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer d) {
        auto* s = static_cast<SettingsView*>(d);
        GamepadToolDialog::present(GTK_WIDGET(gtk_widget_get_root(s->m_root)), s->m_ctx);
    }), this);
    adw_action_row_add_suffix(gpRow, openGpBtn);
    adw_preferences_group_add(toolsGroup, GTK_WIDGET(gpRow));

    gtk_box_append(GTK_BOX(box), GTK_WIDGET(toolsGroup));
    return wrapInPreferencesScroll(box);
}

GtkWidget* SettingsView::buildVersionsPage() {
    GtkWidget* box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 22);
    AdwPreferencesGroup* grp = ADW_PREFERENCES_GROUP(adw_preferences_group_new());
    adw_preferences_group_set_title(grp, "Version Management");

    m_betaRow = ADW_SWITCH_ROW(adw_switch_row_new());
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(m_betaRow), "Download Beta Versions");
    g_signal_connect(m_betaRow, "notify::active", G_CALLBACK(+[](GObject*, GParamSpec*, gpointer d) {
        auto* s = static_cast<SettingsView*>(d);
        if (s->m_syncing) return;
        s->m_ctx.config.config().downloadBetaVersions = adw_switch_row_get_active(s->m_betaRow);
        s->m_ctx.config.save();
    }), this);
    adw_preferences_group_add(grp, GTK_WIDGET(m_betaRow));

    m_verifySigRow = ADW_SWITCH_ROW(adw_switch_row_new());
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(m_verifySigRow), "Verify APK Compatibility");
    g_signal_connect(m_verifySigRow, "notify::active", G_CALLBACK(+[](GObject*, GParamSpec*, gpointer d) {
        auto* s = static_cast<SettingsView*>(d);
        if (s->m_syncing) return;
        s->m_ctx.config.config().verifyApkSignatures = adw_switch_row_get_active(s->m_verifySigRow);
        s->m_ctx.config.save();
    }), this);
    adw_preferences_group_add(grp, GTK_WIDGET(m_verifySigRow));

    m_archRow = ADW_COMBO_ROW(adw_combo_row_new());
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(m_archRow), "Preferred Architecture");
    const char* archItems[] = {"auto", "x86_64", "x86", "arm64-v8a", "armeabi-v7a", nullptr};
    adw_combo_row_set_model(m_archRow, G_LIST_MODEL(gtk_string_list_new(archItems)));
    auto onArchChanged = +[](GObject*, GParamSpec*, gpointer d) {
        auto* s = static_cast<SettingsView*>(d);
        if (s->m_syncing) return;
        const char* archs[] = {"auto", "x86_64", "x86", "arm64-v8a", "armeabi-v7a"};
        guint idx = adw_combo_row_get_selected(s->m_archRow);
        if (idx < 5) {
            s->m_ctx.config.config().preferredArch = archs[idx];
            s->m_ctx.config.save();
        }
    };
    g_signal_connect(m_archRow, "notify::selected", G_CALLBACK(onArchChanged), this);
    adw_preferences_group_add(grp, GTK_WIDGET(m_archRow));

    gtk_box_append(GTK_BOX(box), GTK_WIDGET(grp));
    return wrapInPreferencesScroll(box);
}

GtkWidget* SettingsView::buildStoragePage() {
    GtkWidget* box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 22);

    // 1) Import World/Pack & Open URI group
    AdwPreferencesGroup* importGrp = ADW_PREFERENCES_GROUP(adw_preferences_group_new());
    adw_preferences_group_set_title(importGrp, "Import & URIs");

    m_importPackRow = ADW_ACTION_ROW(adw_action_row_new());
    adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(m_importPackRow), FALSE);
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(m_importPackRow), "Import World or Pack");
    GtkWidget* importPackBtn = gtk_button_new_with_label("Import…");
    gtk_widget_set_valign(importPackBtn, GTK_ALIGN_CENTER);
    auto onImportPack = +[](GtkButton*, gpointer d) {
        auto* s = static_cast<SettingsView*>(d);
        GtkFileDialog* dialog = gtk_file_dialog_new();
        gtk_file_dialog_set_title(dialog, "Import Minecraft World or Pack");
        GtkFileFilter* filter = gtk_file_filter_new();
        gtk_file_filter_set_name(filter, "Minecraft (*.mcworld, *.mcpack, *.mcaddon, *.mctemplate, *.mcstructure)");
        gtk_file_filter_add_pattern(filter, "*.mcworld");
        gtk_file_filter_add_pattern(filter, "*.mcpack");
        gtk_file_filter_add_pattern(filter, "*.mcaddon");
        gtk_file_filter_add_pattern(filter, "*.mctemplate");
        gtk_file_filter_add_pattern(filter, "*.mcstructure");
        GListStore* filters = g_list_store_new(GTK_TYPE_FILE_FILTER);
        g_list_store_append(filters, filter);
        gtk_file_dialog_set_filters(dialog, G_LIST_MODEL(filters));
        g_object_unref(filter);
        g_object_unref(filters);

        GtkWidget* root = GTK_WIDGET(gtk_widget_get_root(s->m_root));
        gtk_file_dialog_open(
            dialog, GTK_IS_WINDOW(root) ? GTK_WINDOW(root) : nullptr, nullptr,
            [](GObject* src, GAsyncResult* res, gpointer data) {
                auto* self = static_cast<SettingsView*>(data);
                GError* err = nullptr;
                GFile* f = gtk_file_dialog_open_finish(GTK_FILE_DIALOG(src), res, &err);
                if (err || !f) {
                    if (err) g_error_free(err);
                    return;
                }
                if (char* p = g_file_get_path(f)) {
                    bool sent = self->m_ctx.launcher.importFileOrQueue(p, self->m_ctx.config.config());
                    g_free(p);
                    if (self->m_ctx.showToast) {
                        self->m_ctx.showToast(sent ? "Sent file to running Minecraft." : "Queued file for import on next launch.");
                    }
                    self->refresh();
                }
                g_object_unref(f);
            },
            s);
        g_object_unref(dialog);
    };
    g_signal_connect(importPackBtn, "clicked", G_CALLBACK(onImportPack), this);
    adw_action_row_add_suffix(m_importPackRow, importPackBtn);
    adw_preferences_group_add(importGrp, GTK_WIDGET(m_importPackRow));

    m_uriRow = ADW_ENTRY_ROW(adw_entry_row_new());
    adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(m_uriRow), FALSE);
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(m_uriRow), "Minecraft URI");
    gtk_editable_set_text(GTK_EDITABLE(m_uriRow), "minecraft://");
    GtkWidget* openUriBtn = gtk_button_new_with_label("Open URI");
    gtk_widget_set_valign(openUriBtn, GTK_ALIGN_CENTER);
    g_signal_connect(openUriBtn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer d) {
        auto* s = static_cast<SettingsView*>(d);
        std::string uri = gtk_editable_get_text(GTK_EDITABLE(s->m_uriRow));
        if (uri.empty() || uri == "minecraft://") {
            if (s->m_ctx.showToast) s->m_ctx.showToast("Enter a full minecraft:// URI first.");
            return;
        }
        bool sent = s->m_ctx.launcher.openUriOrQueue(uri, s->m_ctx.config.config());
        if (s->m_ctx.showToast) {
            s->m_ctx.showToast(sent ? "Opened URI in running Minecraft." : "Queued URI to open on next launch.");
        }
        s->refresh();
    }), this);
    adw_entry_row_add_suffix(m_uriRow, openUriBtn);
    adw_preferences_group_add(importGrp, GTK_WIDGET(m_uriRow));

    gtk_box_append(GTK_BOX(box), GTK_WIDGET(importGrp));

    // 2) Game Directories (for current active profile)
    m_profileDirsGroup = ADW_PREFERENCES_GROUP(adw_preferences_group_new());
    adw_preferences_group_set_title(m_profileDirsGroup, "Game Directories");

    m_dataRootRow = makeDirectoryRow("Data Root", &m_ctx);
    m_worldsDirRow = makeDirectoryRow("Worlds", &m_ctx);
    m_resPacksRow = makeDirectoryRow("Resource Packs", &m_ctx);
    m_behPacksRow = makeDirectoryRow("Behaviour Packs", &m_ctx);

    adw_preferences_group_add(m_profileDirsGroup, GTK_WIDGET(m_dataRootRow));
    adw_preferences_group_add(m_profileDirsGroup, GTK_WIDGET(m_worldsDirRow));
    adw_preferences_group_add(m_profileDirsGroup, GTK_WIDGET(m_resPacksRow));
    adw_preferences_group_add(m_profileDirsGroup, GTK_WIDGET(m_behPacksRow));
    gtk_box_append(GTK_BOX(box), GTK_WIDGET(m_profileDirsGroup));

    // 3) Default Game Directories & Cache
    AdwPreferencesGroup* defGrp = ADW_PREFERENCES_GROUP(adw_preferences_group_new());
    adw_preferences_group_set_title(defGrp, "Default Game Directories");

    m_defaultGameDataRow = makeDirectoryRow("Game Data", &m_ctx);
    m_versionsDirRow = makeDirectoryRow("Versions", &m_ctx);
    m_modsDirRow = makeDirectoryRow("Mods", &m_ctx);

    m_cacheSizeRow = ADW_ACTION_ROW(adw_action_row_new());
    adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(m_cacheSizeRow), FALSE);
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(m_cacheSizeRow), "Download Cache");
    GtkWidget* clearBtn = gtk_button_new_with_label("Clear");
    gtk_widget_set_valign(clearBtn, GTK_ALIGN_CENTER);
    g_signal_connect(clearBtn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer d) {
        auto* s = static_cast<SettingsView*>(d);
        s->m_ctx.paths.clearCache();
        s->refresh();
        if (s->m_ctx.showToast) s->m_ctx.showToast("Download cache cleared.");
    }), this);
    adw_action_row_add_suffix(m_cacheSizeRow, clearBtn);

    adw_preferences_group_add(defGrp, GTK_WIDGET(m_defaultGameDataRow));
    adw_preferences_group_add(defGrp, GTK_WIDGET(m_versionsDirRow));
    adw_preferences_group_add(defGrp, GTK_WIDGET(m_modsDirRow));
    adw_preferences_group_add(defGrp, GTK_WIDGET(m_cacheSizeRow));
    gtk_box_append(GTK_BOX(box), GTK_WIDGET(defGrp));

    return wrapInPreferencesScroll(box);
}

GtkWidget* SettingsView::buildDeveloperPage() {
    GtkWidget* box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 22);

    AdwPreferencesGroup* devGrp = ADW_PREFERENCES_GROUP(adw_preferences_group_new());
    adw_preferences_group_set_title(devGrp, "Runtime & Debugging");

    m_swRenderRow = ADW_SWITCH_ROW(adw_switch_row_new());
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(m_swRenderRow), "Force Software Rendering");
    g_signal_connect(m_swRenderRow, "notify::active", G_CALLBACK(+[](GObject*, GParamSpec*, gpointer d) {
        auto* s = static_cast<SettingsView*>(d);
        if (s->m_syncing) return;
        s->m_ctx.config.config().softwareRendering = adw_switch_row_get_active(s->m_swRenderRow);
        s->m_ctx.config.save();
    }), this);
    adw_preferences_group_add(devGrp, GTK_WIDGET(m_swRenderRow));

    m_webrtcRow = ADW_SWITCH_ROW(adw_switch_row_new());
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(m_webrtcRow), "WebRTC Debug Logging");
    g_signal_connect(m_webrtcRow, "notify::active", G_CALLBACK(+[](GObject*, GParamSpec*, gpointer d) {
        auto* s = static_cast<SettingsView*>(d);
        if (s->m_syncing) return;
        s->m_ctx.config.config().webrtcDebug = adw_switch_row_get_active(s->m_webrtcRow);
        s->m_ctx.config.save();
    }), this);
    adw_preferences_group_add(devGrp, GTK_WIDGET(m_webrtcRow));

    m_clientPathRow = ADW_ENTRY_ROW(adw_entry_row_new());
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(m_clientPathRow), "Custom mcpelauncher-client Path");
    g_signal_connect(m_clientPathRow, "changed", G_CALLBACK(+[](GtkEditable*, gpointer d) {
        auto* s = static_cast<SettingsView*>(d);
        if (s->m_syncing) return;
        s->m_ctx.config.config().customClientPath = gtk_editable_get_text(GTK_EDITABLE(s->m_clientPathRow));
        s->m_ctx.config.save();
    }), this);
    adw_preferences_group_add(devGrp, GTK_WIDGET(m_clientPathRow));

    m_v8FlagsRow = ADW_ENTRY_ROW(adw_entry_row_new());
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(m_v8FlagsRow), "Default V8 Engine Flags (-v8f)");
    g_signal_connect(m_v8FlagsRow, "changed", G_CALLBACK(+[](GtkEditable*, gpointer d) {
        auto* s = static_cast<SettingsView*>(d);
        if (s->m_syncing) return;
        s->m_ctx.config.config().defaultV8Flags = gtk_editable_get_text(GTK_EDITABLE(s->m_v8FlagsRow));
        s->m_ctx.config.save();
    }), this);
    adw_preferences_group_add(devGrp, GTK_WIDGET(m_v8FlagsRow));

    AdwActionRow* resetRow = ADW_ACTION_ROW(adw_action_row_new());
    adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(resetRow), FALSE);
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(resetRow), "Reset Launcher Preferences");
    GtkWidget* resetBtn = gtk_button_new_with_label("Reset");
    gtk_widget_add_css_class(resetBtn, "destructive-action");
    gtk_widget_set_valign(resetBtn, GTK_ALIGN_CENTER);
    g_signal_connect(resetBtn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer d) {
        auto* s = static_cast<SettingsView*>(d);
        s->m_ctx.config.resetDefaults();
        s->refresh();
        if (s->m_ctx.showToast) s->m_ctx.showToast("Settings reset to defaults.");
    }), this);
    adw_action_row_add_suffix(resetRow, resetBtn);
    adw_preferences_group_add(devGrp, GTK_WIDGET(resetRow));

    gtk_box_append(GTK_BOX(box), GTK_WIDGET(devGrp));
    return wrapInPreferencesScroll(box);
}

GtkWidget* SettingsView::buildAboutPage() {
    GtkWidget* box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 18);
    gtk_widget_set_halign(box, GTK_ALIGN_FILL);

    GtkWidget* logo = gtk_image_new_from_resource(
        "/io/github/bedrockgtk/Launcher/icons/io.github.bedrockgtk.Launcher.svg");
    gtk_image_set_pixel_size(GTK_IMAGE(logo), 72);
    gtk_box_append(GTK_BOX(box), logo);

    GtkWidget* title = gtk_label_new("Bedrock Launcher (GTK4 / Libadwaita)");
    gtk_widget_add_css_class(title, "title-2");
    gtk_box_append(GTK_BOX(box), title);

    std::string verLine = "Version " BEDROCK_GTK_VERSION " • Made with love by Caffeine 🩷";
    GtkWidget* sub = gtk_label_new(verLine.c_str());
    gtk_widget_add_css_class(sub, "bento-subtitle");
    gtk_box_append(GTK_BOX(box), sub);

    AdwPreferencesGroup* infoGrp = ADW_PREFERENCES_GROUP(adw_preferences_group_new());
    AdwActionRow* clientRow = ADW_ACTION_ROW(adw_action_row_new());
    adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(clientRow), FALSE);
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(clientRow), "Detected Runtime Client");
    adw_action_row_set_subtitle(clientRow, m_ctx.paths.findClientBinary(m_ctx.config.config().customClientPath).c_str());
    adw_preferences_group_add(infoGrp, GTK_WIDGET(clientRow));

    AdwActionRow* backendRow = ADW_ACTION_ROW(adw_action_row_new());
    adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(backendRow), FALSE);
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(backendRow), "Display Session");
    const char* wd = std::getenv("WAYLAND_DISPLAY");
    adw_action_row_set_subtitle(backendRow, (wd && *wd) ? "Wayland Native (GTK4 + Libadwaita + WebKitGTK 6.0)" : "Desktop Session");
    adw_preferences_group_add(infoGrp, GTK_WIDGET(backendRow));

    AdwActionRow* creditsRow = ADW_ACTION_ROW(adw_action_row_new());
    adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(creditsRow), FALSE);
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(creditsRow), "Credits & License");
    adw_action_row_set_subtitle(creditsRow, "Built on minecraft-linux/mcpelauncher-ui-manifest v1.8.9-qt6+");
    GtkWidget* aboutBtn = gtk_button_new_with_label("About");
    gtk_widget_set_valign(aboutBtn, GTK_ALIGN_CENTER);
    g_signal_connect(aboutBtn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer d) {
        auto* s = static_cast<SettingsView*>(d);
        if (s->m_ctx.showAboutDialog) s->m_ctx.showAboutDialog();
    }), this);
    adw_action_row_add_suffix(creditsRow, aboutBtn);
    adw_preferences_group_add(infoGrp, GTK_WIDGET(creditsRow));

    gtk_box_append(GTK_BOX(box), GTK_WIDGET(infoGrp));
    return wrapInPreferencesScroll(box);
}

void SettingsView::refresh() {
    m_syncing = true;
    const auto& cfg = m_ctx.config.config();

    if (m_ctx.googlePlay.isSignedIn()) {
        const std::string& email = m_ctx.googlePlay.account().email;
        applyUserAvatar(m_accountAvatar, m_ctx.paths, email);
        gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(m_accountRow), TRUE);
        adw_preferences_row_set_title(
            ADW_PREFERENCES_ROW(m_accountRow),
            m_emailRevealed ? email.c_str() : censorEmail(email).c_str());
        adw_action_row_set_subtitle(
            m_accountRow,
            m_emailRevealed ? "Click to hide" : "Click to reveal");
        gtk_widget_set_visible(m_checkinRefreshBtn, TRUE);
        gtk_widget_set_sensitive(m_checkinRefreshBtn, TRUE);
        gtk_button_set_label(GTK_BUTTON(m_accountBtn), "Sign Out");
        gtk_widget_remove_css_class(m_accountBtn, "suggested-action");
        gtk_widget_add_css_class(m_accountBtn, "destructive-action");
    } else {
        m_emailRevealed = false;
        const char* user = std::getenv("USER");
        applyUserAvatar(m_accountAvatar, m_ctx.paths, user ? user : "Account");
        gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(m_accountRow), FALSE);
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(m_accountRow), "Not Signed In");
        adw_action_row_set_subtitle(m_accountRow, "");
        gtk_widget_set_visible(m_checkinRefreshBtn, FALSE);
        gtk_button_set_label(GTK_BUTTON(m_accountBtn), "Sign In");
        gtk_widget_remove_css_class(m_accountBtn, "destructive-action");
        gtk_widget_add_css_class(m_accountBtn, "suggested-action");
    }

    adw_combo_row_set_selected(m_themeRow, (cfg.uiTheme == "minecraft") ? 1 : 0);
    const char* packKeys[] = {"solar", "plumpy", "iconsax"};
    guint packIdx = 0;
    for (guint i = 0; i < 3; ++i) {
        if (cfg.iconPack == packKeys[i]) packIdx = i;
    }
    adw_combo_row_set_selected(m_iconPackRow, packIdx);
    adw_combo_row_set_selected(m_heroBgRow, (cfg.heroBackgroundMode == "custom") ? 1 : 0);

    if (cfg.customHeroImagePath.empty()) {
        adw_action_row_set_subtitle(m_customBgRow, "No image selected");
    } else {
        adw_action_row_set_subtitle(m_customBgRow, cfg.customHeroImagePath.c_str());
    }

    adw_switch_row_set_active(m_showLogoRow, cfg.showHeroLogo ? TRUE : FALSE);
    gtk_range_set_value(GTK_RANGE(m_logoSizeScale), static_cast<double>(cfg.heroLogoSize));
    const char* posKeys[] = {"top-center", "center", "top-left", "top-right", "bottom-left"};
    guint posIdx = 0;
    for (guint i = 0; i < 5; ++i) {
        if (cfg.heroLogoPosition == posKeys[i]) posIdx = i;
    }
    adw_combo_row_set_selected(m_logoPosRow, posIdx);

    adw_switch_row_set_active(m_keepOpenRow, cfg.keepLauncherOpen ? TRUE : FALSE);
    adw_switch_row_set_active(m_showLogRow, cfg.showGameLogOnLaunch ? TRUE : FALSE);
    adw_switch_row_set_active(m_checkUpdatesRow, cfg.checkForUpdates ? TRUE : FALSE);
    adw_switch_row_set_active(m_showExitBtnRow, cfg.showSidebarExitButton ? TRUE : FALSE);
    adw_switch_row_set_active(m_chromeOSRow, cfg.chromeOSMode ? TRUE : FALSE);
    adw_switch_row_set_active(m_trialModeRow, cfg.trialMode ? TRUE : FALSE);
    adw_switch_row_set_active(m_keepApksRow, cfg.keepApks ? TRUE : FALSE);

    adw_switch_row_set_active(m_betaRow, cfg.downloadBetaVersions ? TRUE : FALSE);
    adw_switch_row_set_active(m_verifySigRow, cfg.verifyApkSignatures ? TRUE : FALSE);

    const char* archs[] = {"auto", "x86_64", "x86", "arm64-v8a", "armeabi-v7a"};
    guint selectedArch = 0;
    for (guint i = 0; i < 5; ++i) {
        if (cfg.preferredArch == archs[i]) selectedArch = i;
    }
    adw_combo_row_set_selected(m_archRow, selectedArch);

    // Storage import status + active profile directories + default directories
    std::size_t pendingImports = m_ctx.launcher.pendingImportCount();
    if (pendingImports > 0) {
        adw_action_row_set_subtitle(m_importPackRow,
            (std::to_string(pendingImports) + " file(s) queued for next launch").c_str());
    } else {
        adw_action_row_set_subtitle(m_importPackRow, "");
    }

    const Profile* active = m_ctx.profiles.activeProfile();
    std::filesystem::path profRoot =
        (active && active->dataDirCustom && !active->dataDir.empty())
            ? std::filesystem::path(active->dataDir)
            : m_ctx.paths.dataDir();
    std::string profDesc = "Current profile: " + (active ? active->name : std::string("Default"));
    adw_preferences_group_set_description(m_profileDirsGroup, profDesc.c_str());

    setDirectoryRowPath(m_dataRootRow, profRoot, false);
    setDirectoryRowPath(m_worldsDirRow, PathManager::worldsDirFor(profRoot), true);
    setDirectoryRowPath(m_resPacksRow, PathManager::resourcePacksDirFor(profRoot), true);
    setDirectoryRowPath(m_behPacksRow, PathManager::behaviorPacksDirFor(profRoot), true);

    setDirectoryRowPath(m_defaultGameDataRow, m_ctx.paths.dataDir(), false);
    setDirectoryRowPath(m_versionsDirRow, m_ctx.paths.versionsDir(), true);
    setDirectoryRowPath(m_modsDirRow, m_ctx.paths.modsDir(), true);

    auto usage = m_ctx.paths.computeDiskUsage();
    std::string cacheSub = m_ctx.paths.cacheDir().string() + "  •  " + PathManager::formatBytes(usage.cacheBytes);
    adw_action_row_set_subtitle(m_cacheSizeRow, cacheSub.c_str());

    adw_switch_row_set_active(m_swRenderRow, cfg.softwareRendering ? TRUE : FALSE);
    adw_switch_row_set_active(m_webrtcRow, cfg.webrtcDebug ? TRUE : FALSE);
    gtk_editable_set_text(GTK_EDITABLE(m_clientPathRow), cfg.customClientPath.c_str());
    gtk_editable_set_text(GTK_EDITABLE(m_v8FlagsRow), cfg.defaultV8Flags.c_str());

    m_syncing = false;
}

} // namespace bedrock
