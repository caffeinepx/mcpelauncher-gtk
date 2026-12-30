#include "ui/BedrockApp.hpp"

extern "C" {
#include "bedrock-gtk-resources.h"
}
#include "ui/AppContext.hpp"
#include "ui/MainWindow.hpp"

namespace bedrock {

BedrockApp::BedrockApp() {
    m_app = adw_application_new("io.github.bedrockgtk.Launcher", G_APPLICATION_DEFAULT_FLAGS);
    g_signal_connect(m_app, "startup", G_CALLBACK(&BedrockApp::onStartup), this);
    g_signal_connect(m_app, "activate", G_CALLBACK(&BedrockApp::onActivate), this);
}

BedrockApp::~BedrockApp() {
    m_window.reset();
    m_ctx.reset();
    g_clear_object(&m_app);
}

int BedrockApp::run(int argc, char** argv) {
    return g_application_run(G_APPLICATION(m_app), argc, argv);
}

void BedrockApp::onStartup(GApplication* app, gpointer userData) {
    auto* self = static_cast<BedrockApp*>(userData);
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

    // Application actions
    GSimpleAction* prefsAct = g_simple_action_new("preferences", nullptr);
    g_signal_connect(prefsAct, "activate", G_CALLBACK(+[](GSimpleAction*, GVariant*, gpointer d) {
        auto* s = static_cast<BedrockApp*>(d);
        if (s->m_window) s->m_window->navigateTo("settings");
    }), self);
    g_action_map_add_action(G_ACTION_MAP(app), G_ACTION(prefsAct));
    g_object_unref(prefsAct);

    GSimpleAction* importAct = g_simple_action_new("import-apk", nullptr);
    g_signal_connect(importAct, "activate", G_CALLBACK(+[](GSimpleAction*, GVariant*, gpointer d) {
        auto* s = static_cast<BedrockApp*>(d);
        if (s->m_ctx && s->m_ctx->triggerImportApk) s->m_ctx->triggerImportApk();
    }), self);
    g_action_map_add_action(G_ACTION_MAP(app), G_ACTION(importAct));
    g_object_unref(importAct);

    GSimpleAction* openDataAct = g_simple_action_new("open-data-folder", nullptr);
    g_signal_connect(openDataAct, "activate", G_CALLBACK(+[](GSimpleAction*, GVariant*, gpointer d) {
        auto* s = static_cast<BedrockApp*>(d);
        if (s->m_ctx && s->m_ctx->openFolder) s->m_ctx->openFolder(s->m_ctx->paths.dataDir().string());
    }), self);
    g_action_map_add_action(G_ACTION_MAP(app), G_ACTION(openDataAct));
    g_object_unref(openDataAct);

    GSimpleAction* aboutAct = g_simple_action_new("about", nullptr);
    g_signal_connect(aboutAct, "activate", G_CALLBACK(+[](GSimpleAction*, GVariant*, gpointer d) {
        auto* s = static_cast<BedrockApp*>(d);
        if (s->m_ctx && s->m_ctx->showAboutDialog) s->m_ctx->showAboutDialog();
    }), self);
    g_action_map_add_action(G_ACTION_MAP(app), G_ACTION(aboutAct));
    g_object_unref(aboutAct);

    GSimpleAction* quitAct = g_simple_action_new("quit", nullptr);
    g_signal_connect(quitAct, "activate", G_CALLBACK(+[](GSimpleAction*, GVariant*, gpointer d) {
        auto* s = static_cast<BedrockApp*>(d);
        g_application_quit(G_APPLICATION(s->m_app));
    }), self);
    g_action_map_add_action(G_ACTION_MAP(app), G_ACTION(quitAct));
    g_object_unref(quitAct);

    const char* prefAccels[] = {"<Control>comma", nullptr};
    gtk_application_set_accels_for_action(GTK_APPLICATION(app), "app.preferences", prefAccels);
    const char* quitAccels[] = {"<Control>q", nullptr};
    gtk_application_set_accels_for_action(GTK_APPLICATION(app), "app.quit", quitAccels);
}

void BedrockApp::onActivate(GApplication* app, gpointer userData) {
    auto* self = static_cast<BedrockApp*>(userData);
    if (!self->m_window) {
        self->m_ctx = std::make_unique<AppContext>();
        self->m_window = std::make_unique<MainWindow>(ADW_APPLICATION(app), *self->m_ctx);
    }
    self->m_window->present();
}

} // namespace bedrock
