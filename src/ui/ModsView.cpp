#include "ui/ModsView.hpp"

#include "ui/IconManager.hpp"

#include <algorithm>
#include <cctype>
#include <memory>

namespace bedrock {

namespace {

std::string toLower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

void loadIconIntoPicture(GtkWidget* pic, const std::string& localPath) {
    if (!GTK_IS_PICTURE(pic) || localPath.empty()) return;
    GError* err = nullptr;
    GdkTexture* tex = gdk_texture_new_from_filename(localPath.c_str(), &err);
    if (tex) {
        gtk_picture_set_paintable(GTK_PICTURE(pic), GDK_PAINTABLE(tex));
        g_object_unref(tex);
    }
    if (err) g_error_free(err);
}

} // namespace

ModsView::ModsView(AppContext& ctx) : m_ctx(ctx) {
    m_root = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);

    // Header bar with Browse / Installed / FAQ tabs + actions
    GtkWidget* handle = gtk_window_handle_new();
    GtkWidget* header = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_widget_add_css_class(header, "view-header");

    GtkWidget* title = gtk_label_new("Mods");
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
        {"browse", "Browse"},
        {"installed", "Installed"},
        {"faq", "FAQ"},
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
            auto* self = static_cast<ModsView*>(data);
            auto* id = static_cast<std::string*>(g_object_get_data(G_OBJECT(b), "tab-id"));
            if (id) gtk_stack_set_visible_child_name(GTK_STACK(self->m_innerStack), id->c_str());
        }), this);
        gtk_box_append(GTK_BOX(tabsBox), btn);
    }
    gtk_box_append(GTK_BOX(header), tabsBox);

    GtkWidget* installBtn = gtk_button_new_with_label("Install Local…");
    g_signal_connect(installBtn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer data) {
        static_cast<ModsView*>(data)->triggerInstallLocalMod();
    }), this);
    gtk_box_append(GTK_BOX(header), installBtn);

    GtkWidget* folderBtn = IconManager::instance().makeButton("folder", 16);
    gtk_widget_set_tooltip_text(folderBtn, "Open Mods Folder");
    g_signal_connect(folderBtn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer data) {
        auto* self = static_cast<ModsView*>(data);
        if (self->m_ctx.openFolder) self->m_ctx.openFolder(self->m_ctx.paths.modsDir().string());
    }), this);
    gtk_box_append(GTK_BOX(header), folderBtn);

    GtkWidget* refreshBtn = IconManager::instance().makeButton("reload", 16);
    gtk_widget_set_tooltip_text(refreshBtn, "Refresh Mod Catalog");
    g_signal_connect(refreshBtn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer data) {
        auto* self = static_cast<ModsView*>(data);
        self->m_catalogFetched = false;
        self->refresh();
    }), this);
    gtk_box_append(GTK_BOX(header), refreshBtn);

    gtk_box_append(GTK_BOX(header), gtk_window_controls_new(GTK_PACK_END));
    gtk_window_handle_set_child(GTK_WINDOW_HANDLE(handle), header);
    gtk_box_append(GTK_BOX(m_root), handle);

    gtk_stack_add_named(GTK_STACK(m_innerStack), buildBrowsePage(), "browse");
    gtk_stack_add_named(GTK_STACK(m_innerStack), buildInstalledPage(), "installed");
    gtk_stack_add_named(GTK_STACK(m_innerStack), buildFaqPage(), "faq");
    gtk_box_append(GTK_BOX(m_root), m_innerStack);
}

GtkWidget* ModsView::buildBrowsePage() {
    GtkWidget* page = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);

    GtkWidget* searchClamp = adw_clamp_new();
    adw_clamp_set_maximum_size(ADW_CLAMP(searchClamp), 820);
    m_browseSearch = gtk_search_entry_new();
    gtk_widget_set_margin_top(m_browseSearch, 14);
    gtk_widget_set_margin_start(m_browseSearch, 20);
    gtk_widget_set_margin_end(m_browseSearch, 20);
    g_signal_connect(m_browseSearch, "search-changed", G_CALLBACK(+[](GtkSearchEntry*, gpointer data) {
        static_cast<ModsView*>(data)->rebuildBrowseList();
    }), this);
    adw_clamp_set_child(ADW_CLAMP(searchClamp), m_browseSearch);
    gtk_box_append(GTK_BOX(page), searchClamp);

    m_browseStack = gtk_stack_new();
    gtk_widget_set_vexpand(m_browseStack, TRUE);

    // Loading state
    GtkWidget* loadBox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_widget_set_valign(loadBox, GTK_ALIGN_CENTER);
    gtk_widget_set_halign(loadBox, GTK_ALIGN_CENTER);
    GtkWidget* spin = makeCompatSpinner(36);
    gtk_box_append(GTK_BOX(loadBox), spin);
    gtk_box_append(GTK_BOX(loadBox), gtk_label_new("Loading mods from mcpelauncher-moddb…"));
    gtk_stack_add_named(GTK_STACK(m_browseStack), loadBox, "loading");

    // List state
    GtkWidget* scrolled = gtk_scrolled_window_new();
    GtkWidget* clamp = adw_clamp_new();
    adw_clamp_set_maximum_size(ADW_CLAMP(clamp), 820);
    m_browseListBox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_widget_set_valign(m_browseListBox, GTK_ALIGN_START);
    gtk_widget_set_margin_top(m_browseListBox, 16);
    gtk_widget_set_margin_bottom(m_browseListBox, 24);
    gtk_widget_set_margin_start(m_browseListBox, 20);
    gtk_widget_set_margin_end(m_browseListBox, 20);
    adw_clamp_set_child(ADW_CLAMP(clamp), m_browseListBox);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scrolled), clamp);
    gtk_stack_add_named(GTK_STACK(m_browseStack), scrolled, "list");

    // Offline / error state
    GtkWidget* offlinePage = adw_status_page_new();
    adw_status_page_set_icon_name(ADW_STATUS_PAGE(offlinePage), "network-offline-symbolic");
    adw_status_page_set_title(ADW_STATUS_PAGE(offlinePage), "Mod Catalog Unavailable");
    adw_status_page_set_description(ADW_STATUS_PAGE(offlinePage),
        "Could not fetch moddb.json from GitHub. Check your connection or install local .so mods.");
    gtk_stack_add_named(GTK_STACK(m_browseStack), offlinePage, "offline");

    gtk_box_append(GTK_BOX(page), m_browseStack);
    return page;
}

GtkWidget* ModsView::buildInstalledPage() {
    GtkWidget* page = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);

    GtkWidget* searchClamp = adw_clamp_new();
    adw_clamp_set_maximum_size(ADW_CLAMP(searchClamp), 820);
    m_installedSearch = gtk_search_entry_new();
    gtk_widget_set_margin_top(m_installedSearch, 14);
    gtk_widget_set_margin_start(m_installedSearch, 20);
    gtk_widget_set_margin_end(m_installedSearch, 20);
    g_signal_connect(m_installedSearch, "search-changed", G_CALLBACK(+[](GtkSearchEntry*, gpointer data) {
        static_cast<ModsView*>(data)->rebuildInstalledList();
    }), this);
    adw_clamp_set_child(ADW_CLAMP(searchClamp), m_installedSearch);
    gtk_box_append(GTK_BOX(page), searchClamp);

    m_installedStack = gtk_stack_new();
    gtk_widget_set_vexpand(m_installedStack, TRUE);

    GtkWidget* scrolled = gtk_scrolled_window_new();
    GtkWidget* clamp = adw_clamp_new();
    adw_clamp_set_maximum_size(ADW_CLAMP(clamp), 820);

    // valign = START prevents .boxed-list from stretching into an empty box!
    m_installedListBox = gtk_list_box_new();
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(m_installedListBox), GTK_SELECTION_NONE);
    gtk_widget_add_css_class(m_installedListBox, "boxed-list");
    gtk_widget_set_valign(m_installedListBox, GTK_ALIGN_START);
    gtk_widget_set_margin_top(m_installedListBox, 16);
    gtk_widget_set_margin_bottom(m_installedListBox, 24);
    gtk_widget_set_margin_start(m_installedListBox, 20);
    gtk_widget_set_margin_end(m_installedListBox, 20);

    adw_clamp_set_child(ADW_CLAMP(clamp), m_installedListBox);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scrolled), clamp);
    gtk_stack_add_named(GTK_STACK(m_installedStack), scrolled, "list");

    GtkWidget* emptyPage = adw_status_page_new();
    IconManager::instance().setStatusPageIcon(ADW_STATUS_PAGE(emptyPage), "extensions", 48);
    adw_status_page_set_title(ADW_STATUS_PAGE(emptyPage), "No Mods Installed");
    adw_status_page_set_description(ADW_STATUS_PAGE(emptyPage),
        "Download mods from the Browse tab or click 'Install Local…' to add a .so mod.");
    gtk_stack_add_named(GTK_STACK(m_installedStack), emptyPage, "empty");

    gtk_box_append(GTK_BOX(page), m_installedStack);
    return page;
}

GtkWidget* ModsView::buildFaqPage() {
    GtkWidget* scrolled = gtk_scrolled_window_new();
    GtkWidget* clamp = adw_clamp_new();
    adw_clamp_set_maximum_size(ADW_CLAMP(clamp), 740);

    GtkWidget* box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 20);
    gtk_widget_set_margin_top(box, 22);
    gtk_widget_set_margin_bottom(box, 28);
    gtk_widget_set_margin_start(box, 20);
    gtk_widget_set_margin_end(box, 20);

    AdwPreferencesGroup* grp = ADW_PREFERENCES_GROUP(adw_preferences_group_new());
    adw_preferences_group_set_title(grp, "About Launcher Mods");

    AdwActionRow* howRow = ADW_ACTION_ROW(adw_action_row_new());
    adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(howRow), FALSE);
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(howRow), "How Mods Work");
    adw_action_row_set_subtitle(howRow,
        "Mods are native .so libraries stored under <DataRoot>/mods/<name>/<version>/<arch>/. "
        "Downloaded mods can be toggled per profile from the Installed tab.");
    adw_preferences_group_add(grp, GTK_WIDGET(howRow));

    AdwActionRow* contribRow = ADW_ACTION_ROW(adw_action_row_new());
    adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(contribRow), FALSE);
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(contribRow), "Contribute to ModDB");
    adw_action_row_set_subtitle(contribRow, "https://github.com/minecraft-linux/mcpelauncher-moddb");
    GtkWidget* openBtn = gtk_button_new_with_label("Open GitHub");
    gtk_widget_set_valign(openBtn, GTK_ALIGN_CENTER);
    g_signal_connect(openBtn, "clicked", G_CALLBACK(+[](GtkButton* b, gpointer) {
        GtkUriLauncher* l = gtk_uri_launcher_new("https://github.com/minecraft-linux/mcpelauncher-moddb");
        GtkWidget* root = GTK_WIDGET(gtk_widget_get_root(GTK_WIDGET(b)));
        gtk_uri_launcher_launch(l, GTK_IS_WINDOW(root) ? GTK_WINDOW(root) : nullptr, nullptr, nullptr, nullptr);
        g_object_unref(l);
    }), nullptr);
    adw_action_row_add_suffix(contribRow, openBtn);
    adw_preferences_group_add(grp, GTK_WIDGET(contribRow));

    AdwActionRow* warnRow = ADW_ACTION_ROW(adw_action_row_new());
    adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(warnRow), FALSE);
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(warnRow), "Crash Reporting Notice");
    adw_action_row_set_subtitle(warnRow,
        "Do not report crashes to the launcher's issue tracker while third-party mods are enabled.");
    adw_action_row_add_prefix(warnRow, IconManager::instance().makeImage("warning", 20));
    adw_preferences_group_add(grp, GTK_WIDGET(warnRow));

    gtk_box_append(GTK_BOX(box), GTK_WIDGET(grp));
    adw_clamp_set_child(ADW_CLAMP(clamp), box);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scrolled), clamp);
    return scrolled;
}

void ModsView::refresh() {
    m_ctx.mods.scan();
    m_ctx.profiles.pruneMissingMods(m_ctx.mods);
    rebuildInstalledList();
    if (!m_catalogFetched) {
        fetchCatalog();
    } else {
        rebuildBrowseList();
    }
}

void ModsView::fetchCatalog() {
    m_catalogFetched = true;
    gtk_stack_set_visible_child_name(GTK_STACK(m_browseStack), "loading");

    m_ctx.mods.fetchCatalogAsync([this](bool ok, std::vector<RemoteMod> mods, const std::string&) {
        if (!ok || mods.empty()) {
            gtk_stack_set_visible_child_name(GTK_STACK(m_browseStack), "offline");
            return;
        }
        m_remoteMods = std::move(mods);
        rebuildBrowseList();
        gtk_stack_set_visible_child_name(GTK_STACK(m_browseStack), "list");
    });
}

void ModsView::rebuildBrowseList() {
    while (GtkWidget* ch = gtk_widget_get_first_child(m_browseListBox)) {
        gtk_box_remove(GTK_BOX(m_browseListBox), ch);
    }

    std::string query = toLower(gtk_editable_get_text(GTK_EDITABLE(m_browseSearch)));
    for (std::size_t idx = 0; idx < m_remoteMods.size(); ++idx) {
        const auto& mod = m_remoteMods[idx];
        if (!query.empty() && toLower(mod.name).find(query) == std::string::npos &&
            toLower(mod.description).find(query) == std::string::npos) {
            continue;
        }

        GtkWidget* card = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 16);
        gtk_widget_add_css_class(card, "card");
        gtk_widget_add_css_class(card, "mod-browse-card");

        // Mod Icon (64x64 rounded frame)
        GtkWidget* iconFrame = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
        gtk_widget_add_css_class(iconFrame, "mod-icon-frame");
        gtk_widget_set_size_request(iconFrame, 64, 64);
        gtk_widget_set_valign(iconFrame, GTK_ALIGN_CENTER);

        GtkWidget* pic = gtk_picture_new();
        gtk_picture_set_can_shrink(GTK_PICTURE(pic), TRUE);
        gtk_picture_set_content_fit(GTK_PICTURE(pic), GTK_CONTENT_FIT_CONTAIN);
        gtk_widget_set_size_request(pic, 64, 64);
        gtk_box_append(GTK_BOX(iconFrame), pic);
        gtk_box_append(GTK_BOX(card), iconFrame);

        if (!mod.imageUrl.empty()) {
            g_object_ref(pic);
            m_ctx.mods.fetchModIconAsync(mod.name, mod.imageUrl, [pic](const std::string& path) {
                loadIconIntoPicture(pic, path);
                g_object_unref(pic);
            });
        }

        // Mod Info column
        GtkWidget* infoCol = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
        gtk_widget_set_hexpand(infoCol, TRUE);
        gtk_widget_set_valign(infoCol, GTK_ALIGN_CENTER);

        GtkWidget* titleRow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
        GtkWidget* nameLbl = gtk_label_new(mod.name.c_str());
        gtk_widget_add_css_class(nameLbl, "bento-title");
        gtk_label_set_xalign(GTK_LABEL(nameLbl), 0.0f);
        gtk_box_append(GTK_BOX(titleRow), nameLbl);

        if (m_ctx.mods.isAnyVersionInstalled(mod.name)) {
            GtkWidget* badge = gtk_label_new("Installed");
            gtk_widget_add_css_class(badge, "mod-installed-badge");
            gtk_box_append(GTK_BOX(titleRow), badge);
        }
        gtk_box_append(GTK_BOX(infoCol), titleRow);

        GtkWidget* descLbl = gtk_label_new(mod.description.c_str());
        gtk_widget_add_css_class(descLbl, "bento-subtitle");
        gtk_label_set_xalign(GTK_LABEL(descLbl), 0.0f);
        gtk_label_set_wrap(GTK_LABEL(descLbl), TRUE);
        gtk_label_set_lines(GTK_LABEL(descLbl), 2);
        gtk_label_set_ellipsize(GTK_LABEL(descLbl), PANGO_ELLIPSIZE_END);
        gtk_box_append(GTK_BOX(infoCol), descLbl);

        if (!mod.versions.empty()) {
            std::string verInfo = "Latest: " + mod.versions.front().version +
                                  "  •  " + std::to_string(mod.versions.size()) +
                                  (mod.versions.size() == 1 ? " release" : " releases");
            GtkWidget* verLbl = gtk_label_new(verInfo.c_str());
            gtk_widget_add_css_class(verLbl, "caption");
            gtk_widget_add_css_class(verLbl, "dim-label");
            gtk_label_set_xalign(GTK_LABEL(verLbl), 0.0f);
            gtk_box_append(GTK_BOX(infoCol), verLbl);
        }
        gtk_box_append(GTK_BOX(card), infoCol);

        // Open Details / Download button
        GtkWidget* openBtn = gtk_button_new_with_label("Details");
        gtk_widget_set_valign(openBtn, GTK_ALIGN_CENTER);
        g_object_set_data(G_OBJECT(openBtn), "mod-index", GSIZE_TO_POINTER(idx));
        g_signal_connect(openBtn, "clicked", G_CALLBACK(+[](GtkButton* b, gpointer data) {
            auto* self = static_cast<ModsView*>(data);
            std::size_t i = GPOINTER_TO_SIZE(g_object_get_data(G_OBJECT(b), "mod-index"));
            if (i < self->m_remoteMods.size()) {
                self->openModDetailDialog(self->m_remoteMods[i]);
            }
        }), this);
        gtk_box_append(GTK_BOX(card), openBtn);

        gtk_box_append(GTK_BOX(m_browseListBox), card);
    }
}

void ModsView::openModDetailDialog(const RemoteMod& mod) {
    struct DetailState {
        ModsView* view = nullptr;
        RemoteMod mod;
        AdwDialog* dialog = nullptr;
        GtkWidget* progressBox = nullptr;
        GtkWidget* progressBar = nullptr;
        GtkWidget* progressLabel = nullptr;
        GtkWidget* versionsList = nullptr;
        bool closed = false;
        std::function<void()> rebuildVersions;
    };

    auto st = std::make_shared<DetailState>();
    st->view = this;
    st->mod = mod;
    st->dialog = ADW_DIALOG(adw_dialog_new());
    adw_dialog_set_title(st->dialog, mod.name.c_str());
    adw_dialog_set_content_width(st->dialog, 540);
    adw_dialog_set_content_height(st->dialog, 560);

    auto* holder = new std::shared_ptr<DetailState>(st);
    g_object_set_data_full(G_OBJECT(st->dialog), "detail-state", holder, [](gpointer p) {
        delete static_cast<std::shared_ptr<DetailState>*>(p);
    });
    g_signal_connect(st->dialog, "closed", G_CALLBACK(+[](AdwDialog* d, gpointer) {
        if (auto* h = static_cast<std::shared_ptr<DetailState>*>(
                g_object_get_data(G_OBJECT(d), "detail-state"))) {
            (*h)->closed = true;
        }
    }), nullptr);

    GtkWidget* tv = adw_toolbar_view_new();
    AdwHeaderBar* hb = ADW_HEADER_BAR(adw_header_bar_new());
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), GTK_WIDGET(hb));

    GtkWidget* scrolled = gtk_scrolled_window_new();
    GtkWidget* content = gtk_box_new(GTK_ORIENTATION_VERTICAL, 16);
    gtk_widget_set_margin_top(content, 16);
    gtk_widget_set_margin_bottom(content, 24);
    gtk_widget_set_margin_start(content, 20);
    gtk_widget_set_margin_end(content, 20);

    // Header: Icon + Description + Homepage
    GtkWidget* topRow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 16);
    GtkWidget* iconFrame = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_add_css_class(iconFrame, "mod-icon-frame");
    gtk_widget_set_size_request(iconFrame, 84, 84);
    gtk_widget_set_valign(iconFrame, GTK_ALIGN_START);

    GtkWidget* pic = gtk_picture_new();
    gtk_picture_set_can_shrink(GTK_PICTURE(pic), TRUE);
    gtk_picture_set_content_fit(GTK_PICTURE(pic), GTK_CONTENT_FIT_CONTAIN);
    gtk_widget_set_size_request(pic, 84, 84);
    gtk_box_append(GTK_BOX(iconFrame), pic);
    gtk_box_append(GTK_BOX(topRow), iconFrame);

    if (!mod.imageUrl.empty()) {
        g_object_ref(pic);
        m_ctx.mods.fetchModIconAsync(mod.name, mod.imageUrl, [pic](const std::string& path) {
            loadIconIntoPicture(pic, path);
            g_object_unref(pic);
        });
    }

    GtkWidget* textCol = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_widget_set_hexpand(textCol, TRUE);
    GtkWidget* desc = gtk_label_new(mod.description.c_str());
    gtk_label_set_wrap(GTK_LABEL(desc), TRUE);
    gtk_label_set_xalign(GTK_LABEL(desc), 0.0f);
    gtk_box_append(GTK_BOX(textCol), desc);

    if (!mod.homepageUrl.empty()) {
        GtkWidget* homeBtn = gtk_button_new_with_label("Homepage ↗");
        gtk_widget_add_css_class(homeBtn, "flat");
        gtk_widget_add_css_class(homeBtn, "bento-link");
        gtk_widget_set_halign(homeBtn, GTK_ALIGN_START);
        auto* urlCopy = new std::string(mod.homepageUrl);
        g_object_set_data_full(G_OBJECT(homeBtn), "home-url", urlCopy,
                               [](gpointer p) { delete static_cast<std::string*>(p); });
        g_signal_connect(homeBtn, "clicked", G_CALLBACK(+[](GtkButton* b, gpointer) {
            auto* u = static_cast<std::string*>(g_object_get_data(G_OBJECT(b), "home-url"));
            if (!u) return;
            GtkUriLauncher* l = gtk_uri_launcher_new(u->c_str());
            GtkWidget* root = GTK_WIDGET(gtk_widget_get_root(GTK_WIDGET(b)));
            gtk_uri_launcher_launch(l, GTK_IS_WINDOW(root) ? GTK_WINDOW(root) : nullptr, nullptr, nullptr, nullptr);
            g_object_unref(l);
        }), nullptr);
        gtk_box_append(GTK_BOX(textCol), homeBtn);
    }
    gtk_box_append(GTK_BOX(topRow), textCol);
    gtk_box_append(GTK_BOX(content), topRow);

    // Download progress bar
    st->progressBox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    st->progressLabel = gtk_label_new("");
    gtk_label_set_xalign(GTK_LABEL(st->progressLabel), 0.0f);
    gtk_widget_add_css_class(st->progressLabel, "bento-subtitle");
    st->progressBar = gtk_progress_bar_new();
    gtk_box_append(GTK_BOX(st->progressBox), st->progressLabel);
    gtk_box_append(GTK_BOX(st->progressBox), st->progressBar);
    gtk_widget_set_visible(st->progressBox, FALSE);
    gtk_box_append(GTK_BOX(content), st->progressBox);

    // Versions list
    GtkWidget* verTitle = gtk_label_new("Available Versions");
    gtk_widget_add_css_class(verTitle, "heading");
    gtk_label_set_xalign(GTK_LABEL(verTitle), 0.0f);
    gtk_box_append(GTK_BOX(content), verTitle);

    st->versionsList = gtk_list_box_new();
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(st->versionsList), GTK_SELECTION_NONE);
    gtk_widget_add_css_class(st->versionsList, "boxed-list");
    gtk_widget_set_valign(st->versionsList, GTK_ALIGN_START);
    gtk_box_append(GTK_BOX(content), st->versionsList);

    std::weak_ptr<DetailState> weakSt = st;
    st->rebuildVersions = [weakSt]() {
        auto st = weakSt.lock();
        if (!st || st->closed) return;
        while (GtkWidget* ch = gtk_widget_get_first_child(st->versionsList)) {
            gtk_list_box_remove(GTK_LIST_BOX(st->versionsList), ch);
        }

        std::string arch = st->view->m_ctx.config.config().preferredArch;
        if (arch.empty() || arch == "auto") arch = st->view->m_ctx.paths.primaryAbi();
        auto* active = st->view->m_ctx.profiles.activeProfile();

        for (std::size_t vi = 0; vi < st->mod.versions.size(); ++vi) {
            const auto& v = st->mod.versions[vi];
            AdwActionRow* row = ADW_ACTION_ROW(adw_action_row_new());
            adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
            adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), v.version.c_str());

            bool installed = st->view->m_ctx.mods.isModInstalled(st->mod.name, v.version, arch);
            bool hasAsset = v.assets.find(arch) != v.assets.end();
            adw_action_row_set_subtitle(row, (arch + (installed ? " • Installed" : "")).c_str());

            if (!installed) {
                GtkWidget* dlBtn = gtk_button_new_with_label(hasAsset ? "Download" : "Unavailable");
                gtk_widget_set_valign(dlBtn, GTK_ALIGN_CENTER);
                if (hasAsset) gtk_widget_add_css_class(dlBtn, "suggested-action");
                gtk_widget_set_sensitive(dlBtn, hasAsset ? TRUE : FALSE);

                struct DlCtx { std::shared_ptr<DetailState> st; std::size_t verIdx; std::string arch; };
                auto* dctx = new DlCtx{st, vi, arch};
                g_object_set_data_full(G_OBJECT(dlBtn), "dl-ctx", dctx,
                                       [](gpointer p) { delete static_cast<DlCtx*>(p); });
                g_signal_connect(dlBtn, "clicked", G_CALLBACK(+[](GtkButton* b, gpointer) {
                    auto* dc = static_cast<DlCtx*>(g_object_get_data(G_OBJECT(b), "dl-ctx"));
                    if (!dc || dc->st->closed) return;
                    gtk_widget_set_sensitive(GTK_WIDGET(b), FALSE);
                    gtk_widget_set_visible(dc->st->progressBox, TRUE);
                    auto stPtr = dc->st;
                    stPtr->view->m_ctx.mods.downloadModAsync(
                        stPtr->mod, stPtr->mod.versions[dc->verIdx], dc->arch,
                        [stPtr](double frac, const std::string& label) {
                            if (stPtr->closed) return;
                            gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(stPtr->progressBar),
                                                          std::clamp(frac, 0.0, 1.0));
                            gtk_label_set_text(GTK_LABEL(stPtr->progressLabel), label.c_str());
                        },
                        [stPtr](bool ok, const std::string& msg) {
                            if (stPtr->view->m_ctx.refreshAll) stPtr->view->m_ctx.refreshAll();
                            if (stPtr->view->m_ctx.showToast) {
                                stPtr->view->m_ctx.showToast(
                                    ok ? ("Installed " + stPtr->mod.name + " — click Activate to enable.") : msg);
                            }
                            if (stPtr->closed) return;
                            gtk_widget_set_visible(stPtr->progressBox, FALSE);
                            if (stPtr->rebuildVersions) stPtr->rebuildVersions();
                        });
                }), nullptr);
                adw_action_row_add_suffix(row, dlBtn);
            } else {
                ModEntry entry;
                entry.name = st->mod.name;
                entry.version = v.version;
                entry.arch = arch;
                entry.id = st->mod.name + "/" + v.version + "/" + arch;
                entry.fullPath = st->view->m_ctx.mods.modFolderPath(st->mod.name, v.version, arch);

                bool enabled = active && ModManager::isModEnabledInProfile(active->mods, entry);
                GtkWidget* actBtn = gtk_button_new_with_label(enabled ? "Disable" : "Activate");
                gtk_widget_set_valign(actBtn, GTK_ALIGN_CENTER);
                if (!enabled) gtk_widget_add_css_class(actBtn, "suggested-action");

                struct ActCtx { std::shared_ptr<DetailState> st; ModEntry entry; bool enabled; };
                auto* actx = new ActCtx{st, entry, enabled};
                g_object_set_data_full(G_OBJECT(actBtn), "act-ctx", actx,
                                       [](gpointer p) { delete static_cast<ActCtx*>(p); });
                g_signal_connect(actBtn, "clicked", G_CALLBACK(+[](GtkButton* b, gpointer) {
                    auto* ac = static_cast<ActCtx*>(g_object_get_data(G_OBJECT(b), "act-ctx"));
                    if (!ac || ac->st->closed) return;
                    if (auto* prof = ac->st->view->m_ctx.profiles.activeProfile()) {
                        ModManager::setModEnabledInProfile(
                            prof->mods, ac->entry, !ac->enabled,
                            ac->st->view->m_ctx.paths.modsDir().string());
                        ac->st->view->m_ctx.profiles.save();
                        if (ac->st->view->m_ctx.refreshAll) ac->st->view->m_ctx.refreshAll();
                        ac->enabled = !ac->enabled;
                        gtk_button_set_label(b, ac->enabled ? "Disable" : "Activate");
                        if (ac->enabled) gtk_widget_remove_css_class(GTK_WIDGET(b), "suggested-action");
                        else gtk_widget_add_css_class(GTK_WIDGET(b), "suggested-action");
                    }
                }), nullptr);
                adw_action_row_add_suffix(row, actBtn);

                GtkWidget* delBtn = IconManager::instance().makeButton("delete", 16);
                gtk_widget_add_css_class(delBtn, "flat");
                gtk_widget_set_valign(delBtn, GTK_ALIGN_CENTER);
                struct DelCtx { std::shared_ptr<DetailState> st; std::string name; std::string ver; std::string arch; };
                auto* dctx = new DelCtx{st, st->mod.name, v.version, arch};
                g_object_set_data_full(G_OBJECT(delBtn), "del-ctx", dctx,
                                       [](gpointer p) { delete static_cast<DelCtx*>(p); });
                g_signal_connect(delBtn, "clicked", G_CALLBACK(+[](GtkButton* b, gpointer) {
                    auto* dc = static_cast<DelCtx*>(g_object_get_data(G_OBJECT(b), "del-ctx"));
                    if (!dc || dc->st->closed) return;
                    dc->st->view->m_ctx.mods.removeModVersion(dc->name, dc->ver, dc->arch);
                    dc->st->view->m_ctx.profiles.pruneMissingMods(dc->st->view->m_ctx.mods);
                    if (dc->st->view->m_ctx.refreshAll) dc->st->view->m_ctx.refreshAll();
                    if (dc->st->view->m_ctx.showToast) dc->st->view->m_ctx.showToast("Removed " + dc->name);
                    if (dc->st->rebuildVersions) dc->st->rebuildVersions();
                }), nullptr);
                adw_action_row_add_suffix(row, delBtn);
            }

            gtk_list_box_append(GTK_LIST_BOX(st->versionsList), GTK_WIDGET(row));
        }
    };

    st->rebuildVersions();

    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scrolled), content);
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), scrolled);
    adw_dialog_set_child(st->dialog, tv);
    adw_dialog_present(st->dialog, GTK_WIDGET(gtk_widget_get_root(m_root)));
}

void ModsView::rebuildInstalledList() {
    while (GtkWidget* child = gtk_widget_get_first_child(m_installedListBox)) {
        gtk_list_box_remove(GTK_LIST_BOX(m_installedListBox), child);
    }

    const auto& mods = m_ctx.mods.mods();
    if (mods.empty()) {
        gtk_stack_set_visible_child_name(GTK_STACK(m_installedStack), "empty");
        return;
    }
    gtk_stack_set_visible_child_name(GTK_STACK(m_installedStack), "list");

    std::string query = toLower(gtk_editable_get_text(GTK_EDITABLE(m_installedSearch)));
    auto* active = m_ctx.profiles.activeProfile();

    for (const auto& mod : mods) {
        if (!query.empty() && toLower(mod.name).find(query) == std::string::npos &&
            toLower(mod.description).find(query) == std::string::npos) {
            continue;
        }

        AdwSwitchRow* row = ADW_SWITCH_ROW(adw_switch_row_new());
        adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), mod.name.c_str());
        std::string sub = mod.version + " • " + mod.arch;
        if (!mod.description.empty() && mod.description != sub) {
            sub += " — " + mod.description;
        }
        adw_action_row_set_subtitle(ADW_ACTION_ROW(row), sub.c_str());

        bool enabled = active && ModManager::isModEnabledInProfile(active->mods, mod);
        adw_switch_row_set_active(row, enabled ? TRUE : FALSE);

        auto* modCopy = new ModEntry(mod);
        g_object_set_data_full(G_OBJECT(row), "mod-entry", modCopy,
                               [](gpointer p) { delete static_cast<ModEntry*>(p); });
        g_signal_connect(row, "notify::active", G_CALLBACK(+[](GObject* obj, GParamSpec*, gpointer data) {
            auto* self = static_cast<ModsView*>(data);
            auto* entry = static_cast<ModEntry*>(g_object_get_data(obj, "mod-entry"));
            gboolean state = adw_switch_row_get_active(ADW_SWITCH_ROW(obj));
            if (auto* prof = self->m_ctx.profiles.activeProfile(); prof && entry) {
                ModManager::setModEnabledInProfile(
                    prof->mods, *entry, state == TRUE, self->m_ctx.paths.modsDir().string());
                self->m_ctx.profiles.save();
                if (self->m_ctx.refreshAll) self->m_ctx.refreshAll();
            }
        }), this);

        GtkWidget* delBtn = IconManager::instance().makeButton("delete", 16);
        gtk_widget_add_css_class(delBtn, "flat");
        gtk_widget_set_valign(delBtn, GTK_ALIGN_CENTER);
        auto* delCopy = new std::string(mod.id);
        g_object_set_data_full(G_OBJECT(delBtn), "del-id", delCopy,
                               [](gpointer p) { delete static_cast<std::string*>(p); });
        g_signal_connect(delBtn, "clicked", G_CALLBACK(+[](GtkButton* b, gpointer data) {
            auto* self = static_cast<ModsView*>(data);
            auto* id = static_cast<std::string*>(g_object_get_data(G_OBJECT(b), "del-id"));
            if (id && self->m_ctx.mods.removeMod(*id)) {
                self->m_ctx.profiles.pruneMissingMods(self->m_ctx.mods);
                if (self->m_ctx.refreshAll) self->m_ctx.refreshAll();
                if (self->m_ctx.showToast) self->m_ctx.showToast("Removed mod.");
            }
        }), this);
        adw_action_row_add_suffix(ADW_ACTION_ROW(row), delBtn);

        gtk_list_box_append(GTK_LIST_BOX(m_installedListBox), GTK_WIDGET(row));
    }
}

void ModsView::triggerInstallLocalMod() {
    GtkFileDialog* dialog = gtk_file_dialog_new();
    gtk_file_dialog_set_title(dialog, "Install Native Mod (.so)");
    GtkWidget* toplevel = GTK_WIDGET(gtk_widget_get_root(m_root));

    gtk_file_dialog_open(
        dialog, GTK_IS_WINDOW(toplevel) ? GTK_WINDOW(toplevel) : nullptr, nullptr,
        [](GObject* src, GAsyncResult* res, gpointer data) {
            auto* self = static_cast<ModsView*>(data);
            GError* err = nullptr;
            GFile* file = gtk_file_dialog_open_finish(GTK_FILE_DIALOG(src), res, &err);
            if (err || !file) {
                if (err) g_error_free(err);
                return;
            }
            if (char* path = g_file_get_path(file)) {
                std::string installErr;
                bool ok = self->m_ctx.mods.installModFile(path, installErr);
                g_free(path);
                if (self->m_ctx.refreshAll) self->m_ctx.refreshAll();
                if (self->m_ctx.showToast) {
                    self->m_ctx.showToast(ok ? "Mod installed." : installErr);
                }
            }
            g_object_unref(file);
        },
        this);
    g_object_unref(dialog);
}

} // namespace bedrock
