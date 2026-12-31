#include "ui/VersionsView.hpp"

#include "ui/IconManager.hpp"
#include <algorithm>
#include <cctype>
#include <map>
#include <sstream>

namespace bedrock {

namespace {

std::string toLowerStr(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

struct VersionGroupKey {
    int sortMajor = -1;
    int sortMinor = -1;
    std::string label;

    bool operator<(const VersionGroupKey& o) const {
        // Descending newest-first order
        if (sortMajor != o.sortMajor) return sortMajor > o.sortMajor;
        if (sortMinor != o.sortMinor) return sortMinor > o.sortMinor;
        return label < o.label;
    }
};

VersionGroupKey classifyVersion(const std::string& versionName) {
    int major = -1, minor = -1;
    if (std::sscanf(versionName.c_str(), "%d.%d", &major, &minor) == 2) {
        // Yearly numbering (26.x.x, 27.x.x, ...) and Android 1.26.x / 1.27.x
        if (major >= 26) {
            return {major, 0, "Minecraft " + std::to_string(major)};
        }
        if (major == 1 && minor >= 26) {
            return {minor, 0, "Minecraft " + std::to_string(minor)};
        }
        if (major >= 2) {
            return {major, minor, "Minecraft " + std::to_string(major) + "." + std::to_string(minor)};
        }
        if (major == 1) {
            if (minor >= 16) return {1, minor, "Minecraft 1." + std::to_string(minor)};
            if (minor >= 12) return {1, 15, "Minecraft 1.12 – 1.15"};
            if (minor >= 6)  return {1, 11, "Minecraft 1.6 – 1.11"};
            return {1, 5, "Minecraft 1.0 – 1.5"};
        }
        if (major == 0) {
            if (minor >= 14) return {0, 17, "Pocket Edition 0.14 – 0.17"};
            if (minor >= 10) return {0, 13, "Pocket Edition 0.10 – 0.13"};
            return {0, 9, "Pocket Edition 0.5 – 0.9"};
        }
    }
    return {-1, -1, "Other Releases"};
}

} // namespace

VersionsView::VersionsView(AppContext& ctx) : m_ctx(ctx) {
    m_root = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);

    // Header bar
    GtkWidget* handle = gtk_window_handle_new();
    GtkWidget* header = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_widget_add_css_class(header, "view-header");

    GtkWidget* title = gtk_label_new("Versions");
    gtk_widget_add_css_class(title, "view-title");
    gtk_widget_set_hexpand(title, TRUE);
    gtk_label_set_xalign(GTK_LABEL(title), 0.0f);
    gtk_box_append(GTK_BOX(header), title);

    GtkWidget* importBtn = gtk_button_new_with_label("Import APK…");
    gtk_widget_add_css_class(importBtn, "suggested-action");
    g_signal_connect(importBtn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer data) {
        auto* self = static_cast<VersionsView*>(data);
        if (self->m_ctx.triggerImportApk) self->m_ctx.triggerImportApk();
    }), this);
    gtk_box_append(GTK_BOX(header), importBtn);

    GtkWidget* refreshBtn = IconManager::instance().makeButton("reload", 16);
    gtk_widget_set_tooltip_text(refreshBtn, "Refresh Versions");
    g_signal_connect(refreshBtn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer data) {
        auto* self = static_cast<VersionsView*>(data);
        self->m_ctx.versions.scanInstalled();
        self->m_remoteFetched = false;
        self->refresh();
    }), this);
    gtk_box_append(GTK_BOX(header), refreshBtn);

    gtk_box_append(GTK_BOX(header), gtk_window_controls_new(GTK_PACK_END));
    gtk_window_handle_set_child(GTK_WINDOW_HANDLE(handle), header);
    gtk_box_append(GTK_BOX(m_root), handle);

    // Live download progress strip
    m_downloadProgressBox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    gtk_widget_set_margin_top(m_downloadProgressBox, 10);
    gtk_widget_set_margin_start(m_downloadProgressBox, 24);
    gtk_widget_set_margin_end(m_downloadProgressBox, 24);
    m_downloadStatusLabel = gtk_label_new("");
    gtk_widget_set_hexpand(m_downloadStatusLabel, TRUE);
    gtk_label_set_xalign(GTK_LABEL(m_downloadStatusLabel), 0.0f);
    m_downloadProgressBar = gtk_progress_bar_new();
    gtk_widget_set_size_request(m_downloadProgressBar, 220, -1);
    gtk_widget_set_valign(m_downloadProgressBar, GTK_ALIGN_CENTER);
    GtkWidget* cancelBtn = gtk_button_new_with_label("Cancel");
    g_signal_connect(cancelBtn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer data) {
        static_cast<VersionsView*>(data)->m_ctx.googlePlay.cancelDownload();
    }), this);
    gtk_box_append(GTK_BOX(m_downloadProgressBox), m_downloadStatusLabel);
    gtk_box_append(GTK_BOX(m_downloadProgressBox), m_downloadProgressBar);
    gtk_box_append(GTK_BOX(m_downloadProgressBox), cancelBtn);
    gtk_widget_set_visible(m_downloadProgressBox, FALSE);
    gtk_box_append(GTK_BOX(m_root), m_downloadProgressBox);

    // Main scrolled AdwClamp content
    GtkWidget* scrolled = gtk_scrolled_window_new();
    gtk_widget_set_vexpand(scrolled, TRUE);

    GtkWidget* clamp = adw_clamp_new();
    adw_clamp_set_maximum_size(ADW_CLAMP(clamp), 860);
    GtkWidget* content = gtk_box_new(GTK_ORIENTATION_VERTICAL, 18);
    gtk_widget_set_margin_top(content, 20);
    gtk_widget_set_margin_bottom(content, 28);
    gtk_widget_set_margin_start(content, 20);
    gtk_widget_set_margin_end(content, 20);

    // 1) Installed Versions
    GtkWidget* instHeader = gtk_label_new("Installed Versions");
    gtk_widget_add_css_class(instHeader, "heading");
    gtk_label_set_xalign(GTK_LABEL(instHeader), 0.0f);
    gtk_box_append(GTK_BOX(content), instHeader);

    m_installedList = gtk_list_box_new();
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(m_installedList), GTK_SELECTION_NONE);
    gtk_widget_add_css_class(m_installedList, "boxed-list");
    gtk_widget_set_valign(m_installedList, GTK_ALIGN_START);
    gtk_box_append(GTK_BOX(content), m_installedList);

    // Optional Google Play Sign-In Banner
    m_signInBanner = gtk_list_box_new();
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(m_signInBanner), GTK_SELECTION_NONE);
    gtk_widget_add_css_class(m_signInBanner, "boxed-list");
    AdwActionRow* signRow = ADW_ACTION_ROW(adw_action_row_new());
    adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(signRow), FALSE);
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(signRow), "Sign in with Google Play");
    adw_action_row_set_subtitle(signRow,
        "Sign in with a Google account that owns Minecraft: Bedrock Edition to download any version below.");
    GtkWidget* signBtn = gtk_button_new_with_label("Sign In");
    gtk_widget_add_css_class(signBtn, "suggested-action");
    gtk_widget_set_valign(signBtn, GTK_ALIGN_CENTER);
    g_signal_connect(signBtn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer data) {
        auto* self = static_cast<VersionsView*>(data);
        if (self->m_ctx.openGoogleSignIn) self->m_ctx.openGoogleSignIn();
    }), this);
    adw_action_row_add_suffix(signRow, signBtn);
    gtk_list_box_append(GTK_LIST_BOX(m_signInBanner), GTK_WIDGET(signRow));
    gtk_box_append(GTK_BOX(content), m_signInBanner);

    // 2) Search + Show Beta checkmark (OFF by default)
    GtkWidget* filterRow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    gtk_widget_set_margin_top(filterRow, 6);

    m_searchEntry = gtk_search_entry_new();
    gtk_widget_set_hexpand(m_searchEntry, TRUE);
    g_signal_connect(m_searchEntry, "search-changed", G_CALLBACK(+[](GtkSearchEntry*, gpointer data) {
        static_cast<VersionsView*>(data)->rebuildRemoteList();
    }), this);
    gtk_box_append(GTK_BOX(filterRow), m_searchEntry);

    m_showBetaCheck = gtk_check_button_new_with_label("Show Beta");
    gtk_check_button_set_active(GTK_CHECK_BUTTON(m_showBetaCheck), FALSE);
    gtk_widget_set_valign(m_showBetaCheck, GTK_ALIGN_CENTER);
    g_signal_connect(m_showBetaCheck, "toggled", G_CALLBACK(+[](GtkCheckButton*, gpointer data) {
        static_cast<VersionsView*>(data)->rebuildRemoteList();
    }), this);
    gtk_box_append(GTK_BOX(filterRow), m_showBetaCheck);
    gtk_box_append(GTK_BOX(content), filterRow);

    // 3) Version Catalog (AdwExpanderRow major-series accordions, all versions down to 0.5.0)
    m_catalogHeader = gtk_label_new("Version Catalog");
    gtk_widget_add_css_class(m_catalogHeader, "heading");
    gtk_label_set_xalign(GTK_LABEL(m_catalogHeader), 0.0f);
    gtk_box_append(GTK_BOX(content), m_catalogHeader);

    m_remoteList = gtk_list_box_new();
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(m_remoteList), GTK_SELECTION_NONE);
    gtk_widget_add_css_class(m_remoteList, "boxed-list");
    gtk_widget_set_valign(m_remoteList, GTK_ALIGN_START);
    gtk_box_append(GTK_BOX(content), m_remoteList);

    adw_clamp_set_child(ADW_CLAMP(clamp), content);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scrolled), clamp);
    gtk_box_append(GTK_BOX(m_root), scrolled);
}

void VersionsView::refresh() {
    m_ctx.versions.scanInstalled();
    gtk_widget_set_visible(m_signInBanner, m_ctx.googlePlay.isSignedIn() ? FALSE : TRUE);
    rebuildInstalledList();
    if (!m_remoteFetched) {
        fetchRemoteCatalog();
    } else {
        rebuildRemoteList();
    }
}

void VersionsView::rebuildInstalledList() {
    while (GtkWidget* child = gtk_widget_get_first_child(m_installedList)) {
        gtk_list_box_remove(GTK_LIST_BOX(m_installedList), child);
    }

    const auto& installed = m_ctx.versions.installedVersions();
    const Profile* active = m_ctx.profiles.activeProfile();

    if (installed.empty()) {
        AdwActionRow* emptyRow = ADW_ACTION_ROW(adw_action_row_new());
        adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(emptyRow), FALSE);
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(emptyRow), "No Installed Versions");
        adw_action_row_set_subtitle(emptyRow, "Click 'Import APK…' above or download from the catalog below.");
        gtk_list_box_append(GTK_LIST_BOX(m_installedList), GTK_WIDGET(emptyRow));
        return;
    }

    for (const auto& ver : installed) {
        AdwActionRow* row = ADW_ACTION_ROW(adw_action_row_new());
        adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), ver.versionName.c_str());

        std::string sub;
        if (ver.versionCode > 0) sub += "Code " + std::to_string(ver.versionCode) + " • ";
        for (std::size_t i = 0; i < ver.archs.size(); ++i) {
            if (i > 0) sub += ", ";
            sub += ver.archs[i];
        }
        sub += " • " + PathManager::formatBytes(ver.sizeBytes);
        adw_action_row_set_subtitle(row, sub.c_str());

        bool isActive = false;
        if (active) {
            if (active->versionType == VersionType::LockedCode && active->versionCode > 0 && ver.versionCode > 0) {
                isActive = (active->versionCode == ver.versionCode ||
                            active->versionCode - 1000000000 == ver.versionCode);
            } else if (active->versionType == VersionType::LockedDir) {
                isActive = (active->versionDirName == ver.directoryName);
            }
        }

        GtkWidget* useBtn = gtk_button_new_with_label(isActive ? "Active" : "Use");
        gtk_widget_set_valign(useBtn, GTK_ALIGN_CENTER);
        if (isActive) {
            gtk_widget_add_css_class(useBtn, "suggested-action");
            gtk_widget_set_sensitive(useBtn, FALSE);
        }
        struct UseInfo {
            std::string dirName;
            int versionCode;
            std::string arch;
        };
        auto* useInfo = new UseInfo{
            ver.directoryName,
            ver.versionCode,
            ver.archs.empty() ? "" : ver.archs.front()
        };
        g_object_set_data_full(G_OBJECT(useBtn), "use-info", useInfo,
                               [](gpointer p) { delete static_cast<UseInfo*>(p); });
        g_signal_connect(useBtn, "clicked", G_CALLBACK(+[](GtkButton* b, gpointer data) {
            auto* self = static_cast<VersionsView*>(data);
            auto* u = static_cast<UseInfo*>(g_object_get_data(G_OBJECT(b), "use-info"));
            if (auto* prof = self->m_ctx.profiles.activeProfile(); prof && u) {
                if (u->versionCode > 0) {
                    prof->versionType = VersionType::LockedCode;
                    prof->versionCode = u->versionCode;
                    prof->versionDirName = u->dirName;
                    prof->arch = u->arch;
                } else {
                    prof->versionType = VersionType::LockedDir;
                    prof->versionCode = 0;
                    prof->versionDirName = u->dirName;
                    prof->arch = u->arch;
                }
                self->m_ctx.profiles.save();
                if (self->m_ctx.refreshAll) self->m_ctx.refreshAll();
                if (self->m_ctx.showToast) self->m_ctx.showToast("Active version set to " + u->dirName);
            }
        }), this);
        adw_action_row_add_suffix(row, useBtn);

        GtkWidget* delBtn = IconManager::instance().makeButton("delete", 16);
        gtk_widget_add_css_class(delBtn, "flat");
        gtk_widget_set_valign(delBtn, GTK_ALIGN_CENTER);
        gtk_widget_set_tooltip_text(delBtn, "Delete Version");
        auto* delCopy = new std::string(ver.directoryName);
        g_object_set_data_full(G_OBJECT(delBtn), "del-dir", delCopy,
                               [](gpointer p) { delete static_cast<std::string*>(p); });
        g_signal_connect(delBtn, "clicked", G_CALLBACK(+[](GtkButton* b, gpointer data) {
            auto* self = static_cast<VersionsView*>(data);
            auto* d = static_cast<std::string*>(g_object_get_data(G_OBJECT(b), "del-dir"));
            if (!d) return;
            if (self->m_ctx.versions.deleteVersion(*d)) {
                if (self->m_ctx.refreshAll) self->m_ctx.refreshAll();
                if (self->m_ctx.showToast) self->m_ctx.showToast("Deleted version " + *d);
            }
        }), this);
        adw_action_row_add_suffix(row, delBtn);

        gtk_list_box_append(GTK_LIST_BOX(m_installedList), GTK_WIDGET(row));
    }
}

void VersionsView::fetchRemoteCatalog() {
    m_remoteFetched = true;
    while (GtkWidget* child = gtk_widget_get_first_child(m_remoteList)) {
        gtk_list_box_remove(GTK_LIST_BOX(m_remoteList), child);
    }
    AdwActionRow* loadingRow = ADW_ACTION_ROW(adw_action_row_new());
    adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(loadingRow), FALSE);
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(loadingRow), "Loading version catalog…");
    gtk_list_box_append(GTK_LIST_BOX(m_remoteList), GTK_WIDGET(loadingRow));

    m_ctx.versions.fetchRemoteCatalogAsync(
        m_ctx.config.config().preferredArch,
        [this](bool ok, std::vector<RemoteVersion> list, const std::string&) {
            if (ok) m_remoteCatalog = std::move(list);
            rebuildRemoteList();
        });
}

GtkWidget* VersionsView::buildRemoteVersionRow(const RemoteVersion& rv) {
    AdwActionRow* row = ADW_ACTION_ROW(adw_action_row_new());
    adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), rv.versionName.c_str());

    std::string sub = "Code " + std::to_string(rv.versionCode) + " • " + rv.arch;
    adw_action_row_set_subtitle(row, sub.c_str());

    // Only beta releases show the amber BETA pill
    if (rv.isBeta) {
        GtkWidget* badge = gtk_label_new("BETA");
        gtk_widget_add_css_class(badge, "badge-beta");
        gtk_widget_set_valign(badge, GTK_ALIGN_CENTER);
        adw_action_row_add_suffix(row, badge);
    }

    bool installed = m_ctx.versions.findByCode(rv.versionCode) != nullptr;
    if (installed) {
        GtkWidget* instLbl = gtk_label_new("Installed");
        gtk_widget_add_css_class(instLbl, "dim-label");
        gtk_widget_set_valign(instLbl, GTK_ALIGN_CENTER);
        adw_action_row_add_suffix(row, instLbl);
    } else {
        GtkWidget* dlBtn = gtk_button_new_with_label("Download");
        gtk_widget_set_valign(dlBtn, GTK_ALIGN_CENTER);
        gtk_widget_set_sensitive(dlBtn, m_ctx.googlePlay.isSignedIn() ? TRUE : FALSE);

        struct DlInfo { int code; std::string name; };
        auto* info = new DlInfo{rv.versionCode, rv.versionName};
        g_object_set_data_full(G_OBJECT(dlBtn), "dl-info", info,
                               [](gpointer p) { delete static_cast<DlInfo*>(p); });
        g_signal_connect(dlBtn, "clicked", G_CALLBACK(+[](GtkButton* b, gpointer data) {
            auto* self = static_cast<VersionsView*>(data);
            auto* i = static_cast<DlInfo*>(g_object_get_data(G_OBJECT(b), "dl-info"));
            if (!i) return;
            gtk_widget_set_visible(self->m_downloadProgressBox, TRUE);
            gtk_label_set_text(GTK_LABEL(self->m_downloadStatusLabel),
                               ("Starting download of " + i->name + "...").c_str());
            gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(self->m_downloadProgressBar), 0.02);
            self->m_ctx.googlePlay.downloadVersionAsync(
                i->code, i->name,
                [self](double frac, const std::string& st) {
                    gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(self->m_downloadProgressBar),
                                                  std::clamp(frac, 0.0, 1.0));
                    gtk_label_set_text(GTK_LABEL(self->m_downloadStatusLabel), st.c_str());
                },
                [self](bool, const std::string& msg) {
                    gtk_widget_set_visible(self->m_downloadProgressBox, FALSE);
                    if (self->m_ctx.refreshAll) self->m_ctx.refreshAll();
                    if (self->m_ctx.showToast) self->m_ctx.showToast(msg);
                });
        }), this);
        adw_action_row_add_suffix(row, dlBtn);
    }

    return GTK_WIDGET(row);
}

void VersionsView::rebuildRemoteList() {
    while (GtkWidget* child = gtk_widget_get_first_child(m_remoteList)) {
        gtk_list_box_remove(GTK_LIST_BOX(m_remoteList), child);
    }

    if (m_remoteCatalog.empty()) {
        AdwActionRow* offRow = ADW_ACTION_ROW(adw_action_row_new());
        adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(offRow), FALSE);
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(offRow), "Remote catalog unavailable");
        adw_action_row_set_subtitle(offRow, "Check your internet connection or use 'Import APK…' for offline installation.");
        gtk_list_box_append(GTK_LIST_BOX(m_remoteList), GTK_WIDGET(offRow));
        return;
    }

    bool showBeta = gtk_check_button_get_active(GTK_CHECK_BUTTON(m_showBetaCheck)) == TRUE;
    std::string query = toLowerStr(gtk_editable_get_text(GTK_EDITABLE(m_searchEntry)));
    std::map<VersionGroupKey, std::vector<RemoteVersion>> groups;

    for (const auto& rv : m_remoteCatalog) {
        if (!showBeta && rv.isBeta) continue;
        if (!query.empty()) {
            std::string hay = toLowerStr(rv.versionName) + " " + std::to_string(rv.versionCode);
            if (hay.find(query) == std::string::npos) continue;
        }
        groups[classifyVersion(rv.versionName)].push_back(rv);
    }

    if (groups.empty()) {
        AdwActionRow* noneRow = ADW_ACTION_ROW(adw_action_row_new());
        adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(noneRow), FALSE);
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(noneRow), "No matching versions");
        adw_action_row_set_subtitle(noneRow, "Try a different search query or toggle Show Beta.");
        gtk_list_box_append(GTK_LIST_BOX(m_remoteList), GTK_WIDGET(noneRow));
        return;
    }

    bool firstGroup = true;
    for (const auto& [key, items] : groups) {
        AdwExpanderRow* exp = ADW_EXPANDER_ROW(adw_expander_row_new());
        adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(exp), FALSE);
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(exp), key.label.c_str());

        struct LazyGroupData {
            VersionsView* view = nullptr;
            std::vector<RemoteVersion> items;
            bool populated = false;
        };
        auto* lazy = new LazyGroupData{this, items, false};
        g_object_set_data_full(G_OBJECT(exp), "lazy-group", lazy,
                               [](gpointer p) { delete static_cast<LazyGroupData*>(p); });

        auto populateNow = [](AdwExpanderRow* row) {
            auto* ld = static_cast<LazyGroupData*>(g_object_get_data(G_OBJECT(row), "lazy-group"));
            if (!ld || ld->populated) return;
            ld->populated = true;
            for (const auto& rv : ld->items) {
                adw_expander_row_add_row(row, ld->view->buildRemoteVersionRow(rv));
            }
        };

        g_signal_connect(exp, "notify::expanded", G_CALLBACK(+[](GObject* obj, GParamSpec*, gpointer) {
            auto* row = ADW_EXPANDER_ROW(obj);
            if (!adw_expander_row_get_expanded(row)) return;
            auto* ld = static_cast<LazyGroupData*>(g_object_get_data(obj, "lazy-group"));
            if (!ld || ld->populated) return;
            ld->populated = true;
            for (const auto& rv : ld->items) {
                adw_expander_row_add_row(row, ld->view->buildRemoteVersionRow(rv));
            }
        }), nullptr);

        // Auto-expand first group (or matching groups when searching)
        if (firstGroup || !query.empty()) {
            populateNow(exp);
            adw_expander_row_set_expanded(exp, TRUE);
        }
        firstGroup = false;

        gtk_list_box_append(GTK_LIST_BOX(m_remoteList), GTK_WIDGET(exp));
    }
}

} // namespace bedrock
