#include "ui/ToolsDialogs.hpp"

#include "ui/IconManager.hpp"

#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <linux/joystick.h>
#include <sstream>
#include <sys/ioctl.h>
#include <unistd.h>
#include <vector>

namespace fs = std::filesystem;

namespace bedrock {

namespace {

struct DiagnosticItem {
    std::string icon;
    std::string title;
    std::string details;
    std::string wikiUrl;
};

std::vector<DiagnosticItem> runDiagnostics(AppContext& ctx) {
    std::vector<DiagnosticItem> items;

    std::string clientPath = ctx.paths.findClientBinary(ctx.config.config().customClientPath);
    if (::access(clientPath.c_str(), X_OK) != 0) {
        items.push_back({
            "dialog-error-symbolic",
            "Game launcher not found",
            "Could not find executable mcpelauncher-client at '" + clientPath + "'.",
            "https://minecraft-linux.github.io/troubleshooting/index.html"
        });
    } else {
        items.push_back({
            "emblem-ok-symbolic",
            "Game launcher found",
            clientPath,
            ""
        });

        // Run `mcpelauncher-client -v` and inspect GL Renderer / MSA daemon path
        const char* argv[] = {clientPath.c_str(), "-v", nullptr};
        GError* err = nullptr;
        GSubprocess* proc = g_subprocess_newv(
            argv, static_cast<GSubprocessFlags>(G_SUBPROCESS_FLAGS_STDOUT_PIPE | G_SUBPROCESS_FLAGS_STDERR_MERGE), &err);
        if (!proc) {
            items.push_back({
                "dialog-error-symbolic",
                "Failed to query launcher version info",
                err ? err->message : "Unable to execute mcpelauncher-client -v",
                ""
            });
            if (err) g_error_free(err);
        } else {
            char* outBuf = nullptr;
            if (g_subprocess_communicate_utf8(proc, nullptr, nullptr, &outBuf, nullptr, nullptr) && outBuf) {
                std::istringstream iss(outBuf);
                std::string line;
                std::string glRenderer;
                std::string msaPath;
                bool sawMsaKey = false;
                while (std::getline(iss, line)) {
                    if (line.rfind("GL Renderer: ", 0) == 0) {
                        glRenderer = line.substr(13);
                    } else if (line.rfind("MSA daemon path: ", 0) == 0) {
                        sawMsaKey = true;
                        msaPath = line.substr(17);
                    }
                }
                g_free(outBuf);

                if (glRenderer.find("llvmpipe") != std::string::npos) {
                    items.push_back({
                        "dialog-warning-symbolic",
                        "Software rendering detected",
                        "GL Renderer is '" + glRenderer + "'. Hardware OpenGL ES acceleration is recommended.",
                        "https://minecraft-linux.github.io/troubleshooting/index.html"
                    });
                } else if (!glRenderer.empty()) {
                    items.push_back({
                        "emblem-ok-symbolic",
                        "Hardware OpenGL renderer detected",
                        glRenderer,
                        ""
                    });
                }

                if (sawMsaKey && msaPath.empty()) {
                    items.push_back({
                        "dialog-warning-symbolic",
                        "MSA daemon not found",
                        "Xbox Live sign-in may not work properly without the MSA daemon.",
                        "https://minecraft-linux.github.io/troubleshooting/index.html"
                    });
                }
            }
            g_object_unref(proc);
        }
    }

    ctx.versions.scanInstalled();
    if (ctx.versions.installedVersions().empty()) {
        items.push_back({
            "dialog-warning-symbolic",
            "No Minecraft versions installed",
            "Import an APK or sign in with Google Play in the Versions tab.",
            ""
        });
    } else {
        items.push_back({
            "emblem-ok-symbolic",
            "Installed versions ready",
            std::to_string(ctx.versions.installedVersions().size()) + " version(s) detected in " + ctx.paths.versionsDir().string(),
            ""
        });
    }

    return items;
}

struct DetectedGamepad {
    std::string devicePath;
    std::string name;
    std::string guid;
    int axes = 0;
    int buttons = 0;
    bool hasMapping = false;
    std::string existingMapping;
};

std::uint16_t readHexSysfs(const fs::path& p) {
    std::ifstream in(p);
    std::string s;
    if (!std::getline(in, s)) return 0;
    try {
        return static_cast<std::uint16_t>(std::stoul(s, nullptr, 16));
    } catch (...) {
        return 0;
    }
}

std::string buildSdlGuid(std::uint16_t bus, std::uint16_t vendor, std::uint16_t product, std::uint16_t version) {
    auto le16 = [](std::uint16_t v) {
        std::ostringstream o;
        o << std::hex << std::setfill('0') << std::setw(2) << (v & 0xFF)
          << std::setw(2) << ((v >> 8) & 0xFF);
        return o.str();
    };
    return le16(bus) + "0000" + le16(vendor) + "0000" + le16(product) + "0000" + le16(version) + "0000";
}

bool findMappingInDb(const fs::path& dbPath, const std::string& guid, std::string& outLine) {
    std::ifstream in(dbPath);
    if (!in.is_open()) return false;
    std::string line;
    while (std::getline(in, line)) {
        if (line.empty() || line[0] == '#') continue;
        if (line.rfind(guid + ",", 0) == 0) {
            outLine = line;
            return true;
        }
    }
    return false;
}

std::vector<DetectedGamepad> scanGamepads(const PathManager& paths) {
    std::vector<DetectedGamepad> list;
    for (int i = 0; i < 16; ++i) {
        std::string dev = "/dev/input/js" + std::to_string(i);
        int fd = ::open(dev.c_str(), O_RDONLY | O_NONBLOCK);
        if (fd < 0) continue;

        DetectedGamepad gp;
        gp.devicePath = dev;
        char nameBuf[128] = {0};
        if (::ioctl(fd, JSIOCGNAME(sizeof(nameBuf)), nameBuf) >= 0) {
            gp.name = nameBuf;
        } else {
            gp.name = "Joystick " + std::to_string(i);
        }
        unsigned char axes = 0, buttons = 0;
        ::ioctl(fd, JSIOCGAXES, &axes);
        ::ioctl(fd, JSIOCGBUTTONS, &buttons);
        gp.axes = axes;
        gp.buttons = buttons;
        ::close(fd);

        fs::path idDir = fs::path("/sys/class/input") / ("js" + std::to_string(i)) / "device" / "id";
        auto bus = readHexSysfs(idDir / "bustype");
        auto vendor = readHexSysfs(idDir / "vendor");
        auto product = readHexSysfs(idDir / "product");
        auto version = readHexSysfs(idDir / "version");
        gp.guid = buildSdlGuid(bus, vendor, product, version);

        if (findMappingInDb(paths.gamecontrollerDbPath(), gp.guid, gp.existingMapping) ||
            findMappingInDb("/usr/share/mcpelauncher/gamecontrollerdb.txt", gp.guid, gp.existingMapping)) {
            gp.hasMapping = true;
        }
        list.push_back(std::move(gp));
    }
    return list;
}

} // namespace

void TroubleshooterDialog::present(GtkWidget* parent, AppContext& ctx) {
    AdwDialog* dialog = ADW_DIALOG(adw_dialog_new());
    adw_dialog_set_title(dialog, "Troubleshooter");
    adw_dialog_set_content_width(dialog, 520);
    adw_dialog_set_content_height(dialog, 440);

    GtkWidget* tv = adw_toolbar_view_new();
    AdwHeaderBar* hb = ADW_HEADER_BAR(adw_header_bar_new());
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), GTK_WIDGET(hb));

    GtkWidget* scrolled = gtk_scrolled_window_new();
    GtkWidget* box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 16);
    gtk_widget_set_margin_top(box, 16);
    gtk_widget_set_margin_bottom(box, 20);
    gtk_widget_set_margin_start(box, 18);
    gtk_widget_set_margin_end(box, 18);

    AdwPreferencesGroup* grp = ADW_PREFERENCES_GROUP(adw_preferences_group_new());
    adw_preferences_group_set_title(grp, "System & Launcher Checks");

    auto items = runDiagnostics(ctx);
    for (const auto& item : items) {
        AdwActionRow* row = ADW_ACTION_ROW(adw_action_row_new());
        adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), item.title.c_str());
        adw_action_row_set_subtitle(row, item.details.c_str());
        GtkWidget* icon = gtk_image_new_from_icon_name(item.icon.c_str());
        adw_action_row_add_prefix(row, icon);

        if (!item.wikiUrl.empty()) {
            GtkWidget* helpBtn = gtk_button_new_with_label("Wiki");
            gtk_widget_set_valign(helpBtn, GTK_ALIGN_CENTER);
            auto* urlCopy = new std::string(item.wikiUrl);
            g_object_set_data_full(G_OBJECT(helpBtn), "wiki-url", urlCopy,
                                   [](gpointer p) { delete static_cast<std::string*>(p); });
            g_signal_connect(helpBtn, "clicked", G_CALLBACK(+[](GtkButton* b, gpointer) {
                auto* u = static_cast<std::string*>(g_object_get_data(G_OBJECT(b), "wiki-url"));
                if (!u) return;
                GtkUriLauncher* l = gtk_uri_launcher_new(u->c_str());
                GtkWidget* root = GTK_WIDGET(gtk_widget_get_root(GTK_WIDGET(b)));
                gtk_uri_launcher_launch(l, GTK_IS_WINDOW(root) ? GTK_WINDOW(root) : nullptr, nullptr, nullptr, nullptr);
                g_object_unref(l);
            }), nullptr);
            adw_action_row_add_suffix(row, helpBtn);
        }
        adw_preferences_group_add(grp, GTK_WIDGET(row));
    }

    gtk_box_append(GTK_BOX(box), GTK_WIDGET(grp));
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scrolled), box);
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), scrolled);
    adw_dialog_set_child(dialog, tv);
    adw_dialog_present(dialog, parent);
}

void GamepadToolDialog::present(GtkWidget* parent, AppContext& ctx) {
    struct State {
        AppContext* ctx = nullptr;
        AdwDialog* dialog = nullptr;
        GtkWidget* contentBox = nullptr;
        std::vector<DetectedGamepad> gamepads;
        AdwEntryRow* mappingRow = nullptr;
    };

    auto* st = new State();
    st->ctx = &ctx;
    st->dialog = ADW_DIALOG(adw_dialog_new());
    adw_dialog_set_title(st->dialog, "Gamepad Tool");
    adw_dialog_set_content_width(st->dialog, 520);
    adw_dialog_set_content_height(st->dialog, 420);

    g_signal_connect(st->dialog, "closed", G_CALLBACK(+[](AdwDialog*, gpointer d) {
        delete static_cast<State*>(d);
    }), st);

    GtkWidget* tv = adw_toolbar_view_new();
    AdwHeaderBar* hb = ADW_HEADER_BAR(adw_header_bar_new());
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), GTK_WIDGET(hb));

    GtkWidget* scrolled = gtk_scrolled_window_new();
    st->contentBox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 16);
    gtk_widget_set_margin_top(st->contentBox, 16);
    gtk_widget_set_margin_bottom(st->contentBox, 20);
    gtk_widget_set_margin_start(st->contentBox, 18);
    gtk_widget_set_margin_end(st->contentBox, 18);

    auto populate = [](State* s) {
        while (GtkWidget* ch = gtk_widget_get_first_child(s->contentBox)) {
            gtk_box_remove(GTK_BOX(s->contentBox), ch);
        }
        s->gamepads = scanGamepads(s->ctx->paths);
        if (s->gamepads.empty()) {
            GtkWidget* empty = adw_status_page_new();
            adw_status_page_set_icon_name(ADW_STATUS_PAGE(empty), "input-gaming-symbolic");
            adw_status_page_set_title(ADW_STATUS_PAGE(empty), "No Gamepads Found");
            adw_status_page_set_description(ADW_STATUS_PAGE(empty),
                "Connect a controller via USB or Bluetooth and click Refresh.");
            gtk_box_append(GTK_BOX(s->contentBox), empty);
            return;
        }

        const auto& gp = s->gamepads.front();
        AdwPreferencesGroup* grp = ADW_PREFERENCES_GROUP(adw_preferences_group_new());
        adw_preferences_group_set_title(grp, "Detected Controller");

        AdwActionRow* nameRow = ADW_ACTION_ROW(adw_action_row_new());
        adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(nameRow), FALSE);
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(nameRow), gp.name.c_str());
        std::string info = gp.devicePath + " • " + std::to_string(gp.buttons) + " buttons, " +
                           std::to_string(gp.axes) + " axes";
        adw_action_row_set_subtitle(nameRow, info.c_str());
        adw_preferences_group_add(grp, GTK_WIDGET(nameRow));

        AdwActionRow* guidRow = ADW_ACTION_ROW(adw_action_row_new());
        adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(guidRow), FALSE);
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(guidRow), "SDL GUID");
        adw_action_row_set_subtitle(guidRow, gp.guid.c_str());
        adw_preferences_group_add(grp, GTK_WIDGET(guidRow));

        AdwActionRow* mapStatus = ADW_ACTION_ROW(adw_action_row_new());
        adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(mapStatus), FALSE);
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(mapStatus), "Mapping Status");
        adw_action_row_set_subtitle(mapStatus, gp.hasMapping ? "Mapped in gamecontrollerdb.txt" : "No mapping found");
        adw_preferences_group_add(grp, GTK_WIDGET(mapStatus));

        s->mappingRow = ADW_ENTRY_ROW(adw_entry_row_new());
        adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(s->mappingRow), FALSE);
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(s->mappingRow), "SDL Mapping Line");
        std::string defLine = gp.hasMapping
            ? gp.existingMapping
            : (gp.guid + "," + gp.name + ",a:b0,b:b1,x:b2,y:b3,back:b6,start:b7,leftshoulder:b4,rightshoulder:b5,leftx:a0,lefty:a1,rightx:a3,righty:a4,platform:Linux,");
        gtk_editable_set_text(GTK_EDITABLE(s->mappingRow), defLine.c_str());
        adw_preferences_group_add(grp, GTK_WIDGET(s->mappingRow));
        gtk_box_append(GTK_BOX(s->contentBox), GTK_WIDGET(grp));

        GtkWidget* saveBtn = gtk_button_new_with_label("Save Mapping to gamecontrollerdb.txt");
        gtk_widget_add_css_class(saveBtn, "suggested-action");
        g_signal_connect(saveBtn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer d) {
            auto* stPtr = static_cast<State*>(d);
            if (!stPtr->mappingRow) return;
            std::string line = gtk_editable_get_text(GTK_EDITABLE(stPtr->mappingRow));
            if (line.empty()) return;
            stPtr->ctx->paths.ensureDirectories();
            std::ofstream out(stPtr->ctx->paths.gamecontrollerDbPath(), std::ios::app);
            if (out.is_open()) {
                out << "\n" << line << "\n";
                if (stPtr->ctx->showToast) {
                    stPtr->ctx->showToast("Saved controller mapping to gamecontrollerdb.txt");
                }
            }
        }), s);
        gtk_box_append(GTK_BOX(s->contentBox), saveBtn);
    };

    GtkWidget* refreshBtn = IconManager::instance().makeButton("reload", 16);
    gtk_widget_set_tooltip_text(refreshBtn, "Refresh Gamepads");
    g_object_set_data(G_OBJECT(refreshBtn), "populate-fn", reinterpret_cast<gpointer>(+populate));
    g_signal_connect(refreshBtn, "clicked", G_CALLBACK(+[](GtkButton* b, gpointer d) {
        auto fn = reinterpret_cast<void(*)(State*)>(g_object_get_data(G_OBJECT(b), "populate-fn"));
        if (fn) fn(static_cast<State*>(d));
    }), st);
    adw_header_bar_pack_start(hb, refreshBtn);

    populate(st);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scrolled), st->contentBox);
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), scrolled);
    adw_dialog_set_child(st->dialog, tv);
    adw_dialog_present(st->dialog, parent);
}

} // namespace bedrock
