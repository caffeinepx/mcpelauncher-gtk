#include "ui/ProfileEditDialog.hpp"

#include "ui/IconManager.hpp"

#include <utility>
#include <vector>

namespace bedrock {

namespace {

struct EnvRowWidgets {
    GtkWidget* row = nullptr;
    GtkWidget* keyEntry = nullptr;
    GtkWidget* valEntry = nullptr;
};

struct VersionChoice {
    std::string dirName;
    int versionCode = 0;
    std::string arch;
};

struct DialogState {
    AppContext* ctx = nullptr;
    AdwDialog* dialog = nullptr;
    bool isNew = false;
    std::string originalName;
    std::vector<VersionChoice> versionOptions; // index 0 = LatestGooglePlay
    std::function<void()> onSaved;

    AdwEntryRow* nameRow = nullptr;
    AdwComboRow* versionRow = nullptr;
    AdwSwitchRow* customSizeRow = nullptr;
    AdwSpinRow* widthRow = nullptr;
    AdwSpinRow* heightRow = nullptr;
    AdwSwitchRow* customDataRow = nullptr;
    AdwEntryRow* dataDirRow = nullptr;

    AdwSwitchRow* forceGlesRow = nullptr;
    AdwSwitchRow* texturePatchRow = nullptr;
    AdwSwitchRow* disableFmodRow = nullptr;
    AdwSwitchRow* emulateTouchRow = nullptr;
    AdwSwitchRow* swRenderRow = nullptr;
    AdwEntryRow* extraArgsRow = nullptr;

    GtkWidget* envListBox = nullptr;
    std::vector<EnvRowWidgets> envRows;
};

void addEnvRow(DialogState* st, const std::string& key, const std::string& val) {
    GtkWidget* row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_margin_top(row, 4);
    gtk_widget_set_margin_bottom(row, 4);
    gtk_widget_set_margin_start(row, 10);
    gtk_widget_set_margin_end(row, 10);

    GtkWidget* kEntry = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(kEntry), "VARIABLE");
    gtk_editable_set_text(GTK_EDITABLE(kEntry), key.c_str());
    gtk_widget_set_hexpand(kEntry, TRUE);

    GtkWidget* eq = gtk_label_new("=");

    GtkWidget* vEntry = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(vEntry), "value");
    gtk_editable_set_text(GTK_EDITABLE(vEntry), val.c_str());
    gtk_widget_set_hexpand(vEntry, TRUE);

    GtkWidget* delBtn = IconManager::instance().makeButton("delete", 16);
    gtk_widget_add_css_class(delBtn, "flat");
    g_object_set_data(G_OBJECT(delBtn), "env-row", row);
    g_signal_connect(delBtn, "clicked", G_CALLBACK(+[](GtkButton* b, gpointer data) {
        auto* s = static_cast<DialogState*>(data);
        GtkWidget* r = GTK_WIDGET(g_object_get_data(G_OBJECT(b), "env-row"));
        for (auto it = s->envRows.begin(); it != s->envRows.end(); ++it) {
            if (it->row == r) {
                gtk_list_box_remove(GTK_LIST_BOX(s->envListBox),
                                    gtk_widget_get_parent(r));
                s->envRows.erase(it);
                break;
            }
        }
    }), st);

    gtk_box_append(GTK_BOX(row), kEntry);
    gtk_box_append(GTK_BOX(row), eq);
    gtk_box_append(GTK_BOX(row), vEntry);
    gtk_box_append(GTK_BOX(row), delBtn);

    gtk_list_box_append(GTK_LIST_BOX(st->envListBox), row);
    st->envRows.push_back({row, kEntry, vEntry});
}

} // namespace

void ProfileEditDialog::present(GtkWidget* parent,
                                AppContext& ctx,
                                const Profile* existing,
                                bool isNew,
                                std::function<void()> onSaved) {
    auto* st = new DialogState();
    st->ctx = &ctx;
    st->isNew = isNew;
    st->onSaved = std::move(onSaved);

    Profile draft = existing ? *existing : Profile{};
    if (isNew) {
        draft.name = "New Profile";
        draft.nameLocked = false;
    }
    st->originalName = draft.name;

    st->dialog = ADW_DIALOG(adw_dialog_new());
    adw_dialog_set_title(st->dialog, isNew ? "New Profile" : "Edit Profile");
    adw_dialog_set_content_width(st->dialog, 520);
    adw_dialog_set_content_height(st->dialog, 620);

    g_signal_connect(st->dialog, "closed", G_CALLBACK(+[](AdwDialog*, gpointer data) {
        delete static_cast<DialogState*>(data);
    }), st);

    GtkWidget* toolbarView = adw_toolbar_view_new();
    AdwHeaderBar* hb = ADW_HEADER_BAR(adw_header_bar_new());
    adw_header_bar_set_show_end_title_buttons(hb, FALSE);
    adw_header_bar_set_show_start_title_buttons(hb, FALSE);

    GtkWidget* cancelBtn = gtk_button_new_with_label("Cancel");
    g_signal_connect(cancelBtn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer data) {
        adw_dialog_close(static_cast<DialogState*>(data)->dialog);
    }), st);
    adw_header_bar_pack_start(hb, cancelBtn);

    GtkWidget* saveBtn = gtk_button_new_with_label("Save");
    gtk_widget_add_css_class(saveBtn, "suggested-action");
    g_signal_connect(saveBtn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer data) {
        auto* s = static_cast<DialogState*>(data);
        Profile out;
        if (!s->isNew) {
            if (auto* orig = s->ctx->profiles.findByName(s->originalName)) {
                out = *orig;
            }
        }
        out.name = gtk_editable_get_text(GTK_EDITABLE(s->nameRow));
        guint selVer = adw_combo_row_get_selected(s->versionRow);
        if (selVer == 0 || selVer >= s->versionOptions.size()) {
            out.versionType = VersionType::LatestGooglePlay;
            out.versionCode = 0;
            out.versionDirName.clear();
            out.arch.clear();
        } else {
            const auto& vc = s->versionOptions[selVer];
            if (vc.versionCode > 0) {
                out.versionType = VersionType::LockedCode;
                out.versionCode = vc.versionCode;
                out.versionDirName = vc.dirName;
                out.arch = vc.arch;
            } else {
                out.versionType = VersionType::LockedDir;
                out.versionCode = 0;
                out.versionDirName = vc.dirName;
                out.arch = vc.arch;
            }
        }
        out.windowCustomSize = adw_switch_row_get_active(s->customSizeRow);
        out.windowWidth = static_cast<int>(adw_spin_row_get_value(s->widthRow));
        out.windowHeight = static_cast<int>(adw_spin_row_get_value(s->heightRow));
        out.dataDirCustom = adw_switch_row_get_active(s->customDataRow);
        out.dataDir = gtk_editable_get_text(GTK_EDITABLE(s->dataDirRow));

        out.forceOpenGLES = adw_switch_row_get_active(s->forceGlesRow);
        out.texturePatch = adw_switch_row_get_active(s->texturePatchRow);
        out.disableFmod = adw_switch_row_get_active(s->disableFmodRow);
        out.emulateTouch = adw_switch_row_get_active(s->emulateTouchRow);
        out.softwareRendering = adw_switch_row_get_active(s->swRenderRow);
        out.extraArgs = gtk_editable_get_text(GTK_EDITABLE(s->extraArgsRow));

        out.envVars.clear();
        for (const auto& er : s->envRows) {
            std::string k = gtk_editable_get_text(GTK_EDITABLE(er.keyEntry));
            std::string v = gtk_editable_get_text(GTK_EDITABLE(er.valEntry));
            if (!k.empty()) out.envVars[k] = v;
        }

        bool ok = s->isNew ? s->ctx->profiles.addProfile(out)
                           : s->ctx->profiles.updateProfile(s->originalName, out);
        if (!ok) {
            if (s->ctx->showToast) s->ctx->showToast("Invalid or duplicate profile name.");
            return;
        }
        if (s->isNew) s->ctx->profiles.setActiveProfile(out.name);
        if (s->onSaved) s->onSaved();
        adw_dialog_close(s->dialog);
    }), st);
    adw_header_bar_pack_end(hb, saveBtn);
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(toolbarView), GTK_WIDGET(hb));

    // Scrollable preferences content
    GtkWidget* scrolled = gtk_scrolled_window_new();
    GtkWidget* content = gtk_box_new(GTK_ORIENTATION_VERTICAL, 20);
    gtk_widget_set_margin_top(content, 16);
    gtk_widget_set_margin_bottom(content, 24);
    gtk_widget_set_margin_start(content, 18);
    gtk_widget_set_margin_end(content, 18);

    // Group 1: Identity & Version
    AdwPreferencesGroup* idGrp = ADW_PREFERENCES_GROUP(adw_preferences_group_new());
    adw_preferences_group_set_title(idGrp, "Identity & Version");

    st->nameRow = ADW_ENTRY_ROW(adw_entry_row_new());
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(st->nameRow), "Profile Name");
    gtk_editable_set_text(GTK_EDITABLE(st->nameRow), draft.name.c_str());
    gtk_widget_set_sensitive(GTK_WIDGET(st->nameRow), draft.nameLocked ? FALSE : TRUE);
    adw_preferences_group_add(idGrp, GTK_WIDGET(st->nameRow));

    st->versionRow = ADW_COMBO_ROW(adw_combo_row_new());
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(st->versionRow), "Minecraft Version");
    GtkStringList* verLabels = gtk_string_list_new(nullptr);
    gtk_string_list_append(verLabels, "Latest Installed");
    st->versionOptions.push_back({"", 0, ""});
    guint selectedIdx = 0;
    for (const auto& v : ctx.versions.installedVersions()) {
        std::string arch = v.archs.empty() ? "" : v.archs.front();
        std::string lbl = v.versionName;
        if (!arch.empty()) lbl += " (" + arch + ")";
        gtk_string_list_append(verLabels, lbl.c_str());
        st->versionOptions.push_back({v.directoryName, v.versionCode, arch});
        bool matchesCode = (draft.versionType == VersionType::LockedCode &&
                            draft.versionCode > 0 && v.versionCode > 0 &&
                            (draft.versionCode == v.versionCode ||
                             draft.versionCode - 1000000000 == v.versionCode));
        bool matchesDir = (draft.versionType == VersionType::LockedDir &&
                           draft.versionDirName == v.directoryName);
        if (matchesCode || matchesDir) {
            selectedIdx = static_cast<guint>(st->versionOptions.size() - 1);
        }
    }
    adw_combo_row_set_model(st->versionRow, G_LIST_MODEL(verLabels));
    adw_combo_row_set_selected(st->versionRow, selectedIdx);
    g_object_unref(verLabels);
    adw_preferences_group_add(idGrp, GTK_WIDGET(st->versionRow));

    st->customSizeRow = ADW_SWITCH_ROW(adw_switch_row_new());
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(st->customSizeRow), "Custom Window Size");
    adw_switch_row_set_active(st->customSizeRow, draft.windowCustomSize ? TRUE : FALSE);
    adw_preferences_group_add(idGrp, GTK_WIDGET(st->customSizeRow));

    st->widthRow = ADW_SPIN_ROW(adw_spin_row_new_with_range(320, 7680, 10));
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(st->widthRow), "Window Width");
    adw_spin_row_set_value(st->widthRow, draft.windowWidth > 0 ? draft.windowWidth : 1280);
    adw_preferences_group_add(idGrp, GTK_WIDGET(st->widthRow));

    st->heightRow = ADW_SPIN_ROW(adw_spin_row_new_with_range(240, 4320, 10));
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(st->heightRow), "Window Height");
    adw_spin_row_set_value(st->heightRow, draft.windowHeight > 0 ? draft.windowHeight : 720);
    adw_preferences_group_add(idGrp, GTK_WIDGET(st->heightRow));

    st->customDataRow = ADW_SWITCH_ROW(adw_switch_row_new());
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(st->customDataRow), "Custom Data Directory");
    adw_switch_row_set_active(st->customDataRow, draft.dataDirCustom ? TRUE : FALSE);
    adw_preferences_group_add(idGrp, GTK_WIDGET(st->customDataRow));

    st->dataDirRow = ADW_ENTRY_ROW(adw_entry_row_new());
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(st->dataDirRow), "Data Directory Path");
    gtk_editable_set_text(GTK_EDITABLE(st->dataDirRow), draft.dataDir.c_str());
    adw_preferences_group_add(idGrp, GTK_WIDGET(st->dataDirRow));

    gtk_box_append(GTK_BOX(content), GTK_WIDGET(idGrp));

    // Group 2: Compatibility & Rendering
    AdwPreferencesGroup* compatGrp = ADW_PREFERENCES_GROUP(adw_preferences_group_new());
    adw_preferences_group_set_title(compatGrp, "Compatibility & Rendering");

    st->forceGlesRow = ADW_SWITCH_ROW(adw_switch_row_new());
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(st->forceGlesRow), "Force OpenGL ES (-fes)");
    adw_switch_row_set_active(st->forceGlesRow, draft.forceOpenGLES ? TRUE : FALSE);
    adw_preferences_group_add(compatGrp, GTK_WIDGET(st->forceGlesRow));

    st->texturePatchRow = ADW_SWITCH_ROW(adw_switch_row_new());
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(st->texturePatchRow), "Texture Patch (1.16–1.17)");
    adw_switch_row_set_active(st->texturePatchRow, draft.texturePatch ? TRUE : FALSE);
    adw_preferences_group_add(compatGrp, GTK_WIDGET(st->texturePatchRow));

    st->disableFmodRow = ADW_SWITCH_ROW(adw_switch_row_new());
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(st->disableFmodRow), "Disable FMOD Audio (-df)");
    adw_switch_row_set_active(st->disableFmodRow, draft.disableFmod ? TRUE : FALSE);
    adw_preferences_group_add(compatGrp, GTK_WIDGET(st->disableFmodRow));

    st->emulateTouchRow = ADW_SWITCH_ROW(adw_switch_row_new());
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(st->emulateTouchRow), "Emulate Touch Input (-et)");
    adw_switch_row_set_active(st->emulateTouchRow, draft.emulateTouch ? TRUE : FALSE);
    adw_preferences_group_add(compatGrp, GTK_WIDGET(st->emulateTouchRow));

    st->swRenderRow = ADW_SWITCH_ROW(adw_switch_row_new());
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(st->swRenderRow), "Software Rendering (LIBGL_ALWAYS_SOFTWARE)");
    adw_switch_row_set_active(st->swRenderRow, draft.softwareRendering ? TRUE : FALSE);
    adw_preferences_group_add(compatGrp, GTK_WIDGET(st->swRenderRow));

    st->extraArgsRow = ADW_ENTRY_ROW(adw_entry_row_new());
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(st->extraArgsRow), "Extra Launch Arguments");
    gtk_editable_set_text(GTK_EDITABLE(st->extraArgsRow), draft.extraArgs.c_str());
    adw_preferences_group_add(compatGrp, GTK_WIDGET(st->extraArgsRow));

    gtk_box_append(GTK_BOX(content), GTK_WIDGET(compatGrp));

    // Group 3: Environment Variables
    GtkWidget* envHeader = gtk_label_new("Environment Variables");
    gtk_widget_add_css_class(envHeader, "heading");
    gtk_label_set_xalign(GTK_LABEL(envHeader), 0.0f);
    gtk_box_append(GTK_BOX(content), envHeader);

    st->envListBox = gtk_list_box_new();
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(st->envListBox), GTK_SELECTION_NONE);
    gtk_widget_add_css_class(st->envListBox, "boxed-list");
    for (const auto& [k, v] : draft.envVars) {
        addEnvRow(st, k, v);
    }
    gtk_box_append(GTK_BOX(content), st->envListBox);

    GtkWidget* addVarBtn = gtk_button_new_with_label("+ Add Variable");
    g_signal_connect(addVarBtn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer data) {
        addEnvRow(static_cast<DialogState*>(data), "", "");
    }), st);
    gtk_box_append(GTK_BOX(content), addVarBtn);

    // Delete profile button for non-Default existing profiles
    if (!isNew && !draft.nameLocked && ctx.profiles.profiles().size() > 1) {
        GtkWidget* delBtn = gtk_button_new_with_label("Delete Profile");
        gtk_widget_add_css_class(delBtn, "destructive-action");
        gtk_widget_set_margin_top(delBtn, 8);
        g_signal_connect(delBtn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer data) {
            auto* s = static_cast<DialogState*>(data);
            if (s->ctx->profiles.deleteProfile(s->originalName)) {
                if (s->onSaved) s->onSaved();
                if (s->ctx->showToast) s->ctx->showToast("Deleted profile " + s->originalName);
                adw_dialog_close(s->dialog);
            }
        }), st);
        gtk_box_append(GTK_BOX(content), delBtn);
    }

    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scrolled), content);
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(toolbarView), scrolled);
    adw_dialog_set_child(st->dialog, toolbarView);
    adw_dialog_present(st->dialog, parent);
}

} // namespace bedrock
