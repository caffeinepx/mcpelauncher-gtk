#include "ui/IconManager.hpp"

#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace bedrock {

namespace {

struct IconMapping {
    const char* file;
    const char* fallbackSymbolic;
};

const std::unordered_map<std::string, IconMapping>& iconTable() {
    static const std::unordered_map<std::string, IconMapping> kTable = {
        {"play",         {"play.png",         "media-playback-start-symbolic"}},
        {"stop",         {"pause.png",        "media-playback-stop-symbolic"}},
        {"download",     {"download.png",     "folder-download-symbolic"}},
        {"extensions",   {"extensions.png",   "application-x-addon-symbolic"}},
        {"news",         {"reader.png",       "text-x-generic-symbolic"}},
        {"terminal",     {"terminal.png",     "utilities-terminal-symbolic"}},
        {"settings",     {"settings.png",     "emblem-system-symbolic"}},
        {"quit",         {"quit.png",         "application-exit-symbolic"}},
        {"reload",       {"reload.png",       "view-refresh-symbolic"}},
        {"folder",       {"folder.png",       "folder-open-symbolic"}},
        {"delete",       {"delete.png",       "user-trash-symbolic"}},
        {"rename",       {"rename.png",       "document-edit-symbolic"}},
        {"more",         {"more.png",         "open-menu-symbolic"}},
        {"chevron-down", {"chevron-down.png", "pan-down-symbolic"}},
        {"copy",         {"copy.png",         "edit-copy-symbolic"}},
        {"save",         {"save.png",         "document-save-symbolic"}},
        {"clear",        {"close.png",        "edit-clear-all-symbolic"}},
        {"warning",      {"warning.png",      "dialog-warning-symbolic"}},
        {"info",         {"info.png",         "dialog-information-symbolic"}},
        {"eye",          {"eye.png",          "view-reveal-symbolic"}},
        {"private",      {"private.png",      "view-conceal-symbolic"}},
    };
    return kTable;
}

bool isValidPack(const std::string& p) {
    return p == "solar" || p == "plumpy" || p == "iconsax";
}

} // namespace

struct _BedrockIconPaintable {
    GObject parent_instance;
    std::string* key;
    int size;
};

struct _BedrockIconPaintableClass {
    GObjectClass parent_class;
};

using BedrockIconPaintable = _BedrockIconPaintable;
using BedrockIconPaintableClass = _BedrockIconPaintableClass;

static void bedrock_icon_paintable_iface_init(GdkPaintableInterface* iface);
static void bedrock_icon_symbolic_iface_init(GtkSymbolicPaintableInterface* iface);

G_DEFINE_TYPE_WITH_CODE(
    BedrockIconPaintable,
    bedrock_icon_paintable,
    G_TYPE_OBJECT,
    G_IMPLEMENT_INTERFACE(GDK_TYPE_PAINTABLE, bedrock_icon_paintable_iface_init)
    G_IMPLEMENT_INTERFACE(GTK_TYPE_SYMBOLIC_PAINTABLE, bedrock_icon_symbolic_iface_init))

static void snapshot_with_rgba(BedrockIconPaintable* self,
                               GdkSnapshot* snapshot,
                               double width,
                               double height,
                               const GdkRGBA* colors,
                               gsize n_colors) {
    if (!self->key || width <= 0.0 || height <= 0.0) return;

    auto& mgr = IconManager::instance();
    const std::string& pack = mgr.pack();

    if (GdkTexture* tex = mgr.getTexture(pack, *self->key)) {
        GdkRGBA fg = (colors && n_colors > 0)
                         ? colors[GTK_SYMBOLIC_COLOR_FOREGROUND]
                         : GdkRGBA{1.0f, 1.0f, 1.0f, 1.0f};
        float m[16] = {
            fg.red, 0.0f, 0.0f, 0.0f,
            0.0f, fg.green, 0.0f, 0.0f,
            0.0f, 0.0f, fg.blue, 0.0f,
            0.0f, 0.0f, 0.0f, fg.alpha
        };
        graphene_matrix_t mat;
        graphene_matrix_init_from_float(&mat, m);
        graphene_vec4_t offset;
        graphene_vec4_init(&offset, 0.0f, 0.0f, 0.0f, 0.0f);

        gtk_snapshot_push_color_matrix(GTK_SNAPSHOT(snapshot), &mat, &offset);
        gdk_paintable_snapshot(GDK_PAINTABLE(tex), snapshot, width, height);
        gtk_snapshot_pop(GTK_SNAPSHOT(snapshot));
        return;
    }

    // Fallback to native GTK symbolic icon theme
    GdkDisplay* display = gdk_display_get_default();
    if (!display) return;
    GtkIconTheme* theme = gtk_icon_theme_get_for_display(display);
    std::string sym = mgr.fallbackSymbolicFor(*self->key);
    int lookupSize = std::max(16, static_cast<int>(std::round(std::max(width, height))));
    GtkIconPaintable* icon = gtk_icon_theme_lookup_icon(
        theme, sym.c_str(), nullptr, lookupSize, 1, GTK_TEXT_DIR_NONE, GTK_ICON_LOOKUP_FORCE_SYMBOLIC);
    if (icon) {
        if (colors && n_colors > 0) {
            gtk_symbolic_paintable_snapshot_symbolic(
                GTK_SYMBOLIC_PAINTABLE(icon), snapshot, width, height, colors, n_colors);
        } else {
            gdk_paintable_snapshot(GDK_PAINTABLE(icon), snapshot, width, height);
        }
        g_object_unref(icon);
    }
}

static void bedrock_icon_snapshot_symbolic(GtkSymbolicPaintable* paintable,
                                           GdkSnapshot* snapshot,
                                           double width,
                                           double height,
                                           const GdkRGBA* colors,
                                           gsize n_colors) {
    snapshot_with_rgba(
        reinterpret_cast<BedrockIconPaintable*>(paintable), snapshot, width, height, colors, n_colors);
}

static void bedrock_icon_snapshot(GdkPaintable* paintable,
                                  GdkSnapshot* snapshot,
                                  double width,
                                  double height) {
    GdkRGBA white{1.0f, 1.0f, 1.0f, 1.0f};
    snapshot_with_rgba(
        reinterpret_cast<BedrockIconPaintable*>(paintable), snapshot, width, height, &white, 1);
}

static int bedrock_icon_get_intrinsic_width(GdkPaintable* paintable) {
    return reinterpret_cast<BedrockIconPaintable*>(paintable)->size;
}

static int bedrock_icon_get_intrinsic_height(GdkPaintable* paintable) {
    return reinterpret_cast<BedrockIconPaintable*>(paintable)->size;
}

static void bedrock_icon_paintable_iface_init(GdkPaintableInterface* iface) {
    iface->snapshot = bedrock_icon_snapshot;
    iface->get_intrinsic_width = bedrock_icon_get_intrinsic_width;
    iface->get_intrinsic_height = bedrock_icon_get_intrinsic_height;
}

static void bedrock_icon_symbolic_iface_init(GtkSymbolicPaintableInterface* iface) {
    iface->snapshot_symbolic = bedrock_icon_snapshot_symbolic;
}

static void bedrock_icon_paintable_finalize(GObject* obj) {
    auto* self = reinterpret_cast<BedrockIconPaintable*>(obj);
    IconManager::instance().unregisterPaintable(self);
    delete self->key;
    self->key = nullptr;
    G_OBJECT_CLASS(bedrock_icon_paintable_parent_class)->finalize(obj);
}

static void bedrock_icon_paintable_class_init(BedrockIconPaintableClass* klass) {
    G_OBJECT_CLASS(klass)->finalize = bedrock_icon_paintable_finalize;
}

static void bedrock_icon_paintable_init(BedrockIconPaintable* self) {
    self->key = new std::string();
    self->size = 18;
}

// =============================================================================
// IconManager Implementation
// =============================================================================

IconManager& IconManager::instance() {
    static IconManager s_inst;
    return s_inst;
}

IconManager::IconManager() = default;

IconManager::~IconManager() {
    for (auto& [k, tex] : m_textureCache) {
        if (tex) g_object_unref(tex);
    }
    m_textureCache.clear();
}

void IconManager::setPack(const std::string& pack) {
    std::string normalized = isValidPack(pack) ? pack : "solar";
    if (m_pack == normalized) return;
    m_pack = normalized;
    for (auto* p : m_activePaintables) {
        gdk_paintable_invalidate_contents(GDK_PAINTABLE(p));
    }
}

GdkTexture* IconManager::getTexture(const std::string& packName, const std::string& key) {
    const auto& tbl = iconTable();
    auto it = tbl.find(key);
    if (it == tbl.end()) return nullptr;

    std::string cacheKey = packName + "/" + it->second.file;
    auto cit = m_textureCache.find(cacheKey);
    if (cit != m_textureCache.end()) {
        return cit->second;
    }

    std::string resPath = "/io/github/bedrockgtk/Launcher/iconpacks/" + cacheKey;
    GdkTexture* tex = gdk_texture_new_from_resource(resPath.c_str());
    m_textureCache[cacheKey] = tex;
    return tex;
}

std::string IconManager::fallbackSymbolicFor(const std::string& key) const {
    const auto& tbl = iconTable();
    auto it = tbl.find(key);
    if (it != tbl.end()) return it->second.fallbackSymbolic;
    return key;
}

void IconManager::registerPaintable(_BedrockIconPaintable* p) {
    m_activePaintables.push_back(p);
}

void IconManager::unregisterPaintable(_BedrockIconPaintable* p) {
    auto it = std::find(m_activePaintables.begin(), m_activePaintables.end(), p);
    if (it != m_activePaintables.end()) {
        m_activePaintables.erase(it);
    }
}

GdkPaintable* IconManager::createPaintable(const std::string& key, int pixelSize) {
    auto* p = static_cast<BedrockIconPaintable*>(
        g_object_new(bedrock_icon_paintable_get_type(), nullptr));
    *p->key = key;
    p->size = pixelSize;
    registerPaintable(p);
    return GDK_PAINTABLE(p);
}

GtkWidget* IconManager::makeImage(const std::string& key, int pixelSize) {
    GdkPaintable* p = createPaintable(key, pixelSize);
    GtkWidget* img = gtk_image_new_from_paintable(p);
    gtk_image_set_pixel_size(GTK_IMAGE(img), pixelSize);
    g_object_unref(p);
    return img;
}

GtkWidget* IconManager::makeButton(const std::string& key, int pixelSize) {
    GtkWidget* btn = gtk_button_new();
    gtk_button_set_child(GTK_BUTTON(btn), makeImage(key, pixelSize));
    return btn;
}

void IconManager::setImageIcon(GtkImage* img, const std::string& key, int pixelSize) {
    GdkPaintable* p = createPaintable(key, pixelSize);
    gtk_image_set_from_paintable(img, p);
    gtk_image_set_pixel_size(img, pixelSize);
    g_object_unref(p);
}

void IconManager::setMenuButtonIcon(GtkMenuButton* btn, const std::string& key, int pixelSize) {
    gtk_menu_button_set_child(btn, makeImage(key, pixelSize));
}

void IconManager::setStatusPageIcon(AdwStatusPage* page, const std::string& key, int pixelSize) {
    GdkPaintable* p = createPaintable(key, pixelSize);
    adw_status_page_set_paintable(page, p);
    g_object_unref(p);
}

} // namespace bedrock
