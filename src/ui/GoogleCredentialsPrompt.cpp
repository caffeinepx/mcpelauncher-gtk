#include "ui/GoogleCredentialsPrompt.hpp"

extern "C" {
#include "bedrock-gtk-resources.h"
}
#include "core/ConfigStore.hpp"
#include "core/PathManager.hpp"

#include <adwaita.h>
#include <cstdio>
#include <filesystem>
#include <json-glib/json-glib.h>

namespace fs = std::filesystem;

namespace bedrock {

namespace {

struct CredentialPromptState {
    std::string modPath;
    std::string email;
    std::string token;
    bool signedIn = false;
    bool approved = false;
    bool useMinecraftTheme = false;
};

void loadSavedGoogleCredentials(const PathManager& paths, CredentialPromptState& state) {
    std::error_code ec;
    auto path = paths.playAccountPath();
    if (!fs::exists(path, ec)) return;

    JsonParser* parser = json_parser_new();
    if (json_parser_load_from_file(parser, path.c_str(), nullptr)) {
        JsonNode* root = json_parser_get_root(parser);
        if (root && JSON_NODE_HOLDS_OBJECT(root)) {
            JsonObject* obj = json_node_get_object(root);
            auto getStr = [&](const char* k) -> std::string {
                if (!json_object_has_member(obj, k)) return "";
                const char* v = json_object_get_string_member(obj, k);
                return v ? v : "";
            };
            state.email = getStr("email");
            state.token = getStr("token");
            state.signedIn = !state.email.empty() && !state.token.empty();
        }
    }
    g_object_unref(parser);
}

void onPromptActivate(GApplication* app, gpointer userData) {
    auto* state = static_cast<CredentialPromptState*>(userData);

    g_resources_register(bedrock_gtk_get_resource());

    AdwStyleManager* styleMgr = adw_style_manager_get_default();
    adw_style_manager_set_color_scheme(styleMgr, ADW_COLOR_SCHEME_DEFAULT);

    GtkCssProvider* css = gtk_css_provider_new();
    gtk_css_provider_load_from_resource(css, "/io/github/bedrockgtk/Launcher/style.css");
    gtk_style_context_add_provider_for_display(
        gdk_display_get_default(),
        GTK_STYLE_PROVIDER(css),
        GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    g_object_unref(css);

    GtkWidget* win = adw_application_window_new(GTK_APPLICATION(app));
    gtk_window_set_title(GTK_WINDOW(win), "Google Play Credentials");
    gtk_window_set_default_size(GTK_WINDOW(win), 460, 260);
    gtk_window_set_resizable(GTK_WINDOW(win), FALSE);
    if (state->useMinecraftTheme) {
        gtk_widget_add_css_class(win, "theme-minecraft");
    }

    GtkWidget* toolbarView = adw_toolbar_view_new();
    GtkWidget* headerBar = adw_header_bar_new();
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(toolbarView), headerBar);

    GtkWidget* content = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_widget_set_margin_top(content, 12);
    gtk_widget_set_margin_bottom(content, 20);
    gtk_widget_set_margin_start(content, 20);
    gtk_widget_set_margin_end(content, 20);

    GtkWidget* heading = gtk_label_new("Mod Requesting Google Credentials");
    gtk_widget_add_css_class(heading, "title-3");
    gtk_label_set_xalign(GTK_LABEL(heading), 0.0f);
    gtk_box_append(GTK_BOX(content), heading);

    GtkWidget* desc = gtk_label_new(
        "A mod is requesting access to your Google Play credentials to verify your Minecraft license:");
    gtk_label_set_wrap(GTK_LABEL(desc), TRUE);
    gtk_label_set_xalign(GTK_LABEL(desc), 0.0f);
    gtk_widget_add_css_class(desc, "dim-label");
    gtk_box_append(GTK_BOX(content), desc);

    GtkWidget* pathCard = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_add_css_class(pathCard, "card");
    GtkWidget* pathLabel = gtk_label_new(state->modPath.empty() ? "Unknown mod" : state->modPath.c_str());
    gtk_label_set_wrap(GTK_LABEL(pathLabel), TRUE);
    gtk_label_set_wrap_mode(GTK_LABEL(pathLabel), PANGO_WRAP_CHAR);
    gtk_label_set_xalign(GTK_LABEL(pathLabel), 0.0f);
    gtk_widget_add_css_class(pathLabel, "monospace");
    gtk_widget_set_margin_top(pathLabel, 10);
    gtk_widget_set_margin_bottom(pathLabel, 10);
    gtk_widget_set_margin_start(pathLabel, 12);
    gtk_widget_set_margin_end(pathLabel, 12);
    gtk_box_append(GTK_BOX(pathCard), pathLabel);
    gtk_box_append(GTK_BOX(content), pathCard);

    GtkWidget* statusLabel = gtk_label_new(
        state->signedIn
            ? "Signed in (click Allow to grant access to this mod)."
            : "Not signed in to Google Play. Sign in via Bedrock GTK Settings first.");
    gtk_label_set_wrap(GTK_LABEL(statusLabel), TRUE);
    gtk_label_set_xalign(GTK_LABEL(statusLabel), 0.0f);
    gtk_widget_add_css_class(statusLabel, state->signedIn ? "caption" : "error");
    gtk_box_append(GTK_BOX(content), statusLabel);

    GtkWidget* spacer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_vexpand(spacer, TRUE);
    gtk_box_append(GTK_BOX(content), spacer);

    GtkWidget* btnRow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_widget_set_halign(btnRow, GTK_ALIGN_END);

    GtkWidget* rejectBtn = gtk_button_new_with_label("Reject");
    g_object_set_data(G_OBJECT(rejectBtn), "prompt-win", win);
    g_signal_connect(rejectBtn, "clicked", G_CALLBACK(+[](GtkButton* b, gpointer data) {
        auto* st = static_cast<CredentialPromptState*>(data);
        st->approved = false;
        auto* w = GTK_WINDOW(g_object_get_data(G_OBJECT(b), "prompt-win"));
        if (w) gtk_window_close(w);
    }), state);
    gtk_box_append(GTK_BOX(btnRow), rejectBtn);

    GtkWidget* allowBtn = gtk_button_new_with_label("Allow");
    gtk_widget_add_css_class(allowBtn, "suggested-action");
    gtk_widget_set_sensitive(allowBtn, state->signedIn ? TRUE : FALSE);
    g_object_set_data(G_OBJECT(allowBtn), "prompt-win", win);
    g_signal_connect(allowBtn, "clicked", G_CALLBACK(+[](GtkButton* b, gpointer data) {
        auto* st = static_cast<CredentialPromptState*>(data);
        if (st->signedIn) {
            std::fprintf(stderr, "CRED=%s:%s\n", st->email.c_str(), st->token.c_str());
            std::fflush(stderr);
            st->approved = true;
        }
        auto* w = GTK_WINDOW(g_object_get_data(G_OBJECT(b), "prompt-win"));
        if (w) gtk_window_close(w);
    }), state);
    gtk_box_append(GTK_BOX(btnRow), allowBtn);

    gtk_box_append(GTK_BOX(content), btnRow);
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(toolbarView), content);
    adw_application_window_set_content(ADW_APPLICATION_WINDOW(win), toolbarView);

    gtk_window_present(GTK_WINDOW(win));
}

} // namespace

int runGoogleCredentialsPrompt(const std::string& modPath) {
    PathManager paths;
    ConfigStore config(paths);

    CredentialPromptState state;
    state.modPath = modPath;
    state.useMinecraftTheme = (config.config().uiTheme == "minecraft");
    loadSavedGoogleCredentials(paths, state);

    AdwApplication* app = adw_application_new(
        "io.github.bedrockgtk.CredentialPrompt",
        G_APPLICATION_NON_UNIQUE);
    g_signal_connect(app, "activate", G_CALLBACK(&onPromptActivate), &state);

    // Pass 0, nullptr so GApplication does not reject --request-google-credentials / -v / --mod
    g_application_run(G_APPLICATION(app), 0, nullptr);
    g_object_unref(app);

    return state.approved ? 0 : 1;
}

} // namespace bedrock
