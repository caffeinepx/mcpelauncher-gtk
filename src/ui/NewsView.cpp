#include "ui/NewsView.hpp"

#include "ui/IconManager.hpp"
#include <algorithm>

namespace bedrock {

namespace {

struct _BedrockFadedImagePaintable {
    GObject parent_instance;
    GdkTexture* texture;
};

struct _BedrockFadedImagePaintableClass {
    GObjectClass parent_class;
};

using BedrockFadedImagePaintable = _BedrockFadedImagePaintable;
using BedrockFadedImagePaintableClass = _BedrockFadedImagePaintableClass;

static void faded_image_paintable_iface_init(GdkPaintableInterface* iface);

G_DEFINE_TYPE_WITH_CODE(
    BedrockFadedImagePaintable,
    bedrock_faded_image_paintable,
    G_TYPE_OBJECT,
    G_IMPLEMENT_INTERFACE(GDK_TYPE_PAINTABLE, faded_image_paintable_iface_init))

static void faded_image_snapshot(GdkPaintable* paintable,
                                 GdkSnapshot* snapshot,
                                 double width,
                                 double height) {
    auto* self = reinterpret_cast<BedrockFadedImagePaintable*>(paintable);
    if (!self->texture || width <= 1.0 || height <= 1.0) return;

    float w = static_cast<float>(width);
    float h = static_cast<float>(height);
    float rx = w * 0.36f;
    float rw = w - rx;
    float rh = h;

    float texW = static_cast<float>(gdk_texture_get_width(self->texture));
    float texH = static_cast<float>(gdk_texture_get_height(self->texture));
    if (texW <= 0.0f || texH <= 0.0f) return;

    float scale = std::max(rw / texW, rh / texH);
    float drawW = texW * scale;
    float drawH = texH * scale;
    float drawX = rx + (rw - drawW) * 0.5f;
    float drawY = (rh - drawH) * 0.5f;

    graphene_rect_t fullRect = GRAPHENE_RECT_INIT(0.0f, 0.0f, w, h);
    graphene_rect_t clipRect = GRAPHENE_RECT_INIT(rx, 0.0f, rw, rh);
    graphene_rect_t drawRect = GRAPHENE_RECT_INIT(drawX, drawY, drawW, drawH);

    // Outer mask: soft fade along the bottom edge
    gtk_snapshot_push_mask(GTK_SNAPSHOT(snapshot), GSK_MASK_MODE_ALPHA);
    {
        graphene_point_t vStart = GRAPHENE_POINT_INIT(0.0f, 0.0f);
        graphene_point_t vEnd = GRAPHENE_POINT_INIT(0.0f, h);
        const GskColorStop vStops[] = {
            {0.00f, {1.0f, 1.0f, 1.0f, 0.85f}},
            {0.62f, {1.0f, 1.0f, 1.0f, 0.78f}},
            {0.86f, {1.0f, 1.0f, 1.0f, 0.28f}},
            {1.00f, {1.0f, 1.0f, 1.0f, 0.00f}},
        };
        gtk_snapshot_append_linear_gradient(
            GTK_SNAPSHOT(snapshot), &fullRect, &vStart, &vEnd, vStops, G_N_ELEMENTS(vStops));
    }
    gtk_snapshot_pop(GTK_SNAPSHOT(snapshot));

    // Inner mask: soft fade along the left edge so text on the left stays crisp
    gtk_snapshot_push_mask(GTK_SNAPSHOT(snapshot), GSK_MASK_MODE_ALPHA);
    {
        graphene_point_t hStart = GRAPHENE_POINT_INIT(0.0f, 0.0f);
        graphene_point_t hEnd = GRAPHENE_POINT_INIT(w, 0.0f);
        const GskColorStop hStops[] = {
            {0.00f, {1.0f, 1.0f, 1.0f, 0.00f}},
            {0.36f, {1.0f, 1.0f, 1.0f, 0.00f}},
            {0.54f, {1.0f, 1.0f, 1.0f, 0.45f}},
            {0.76f, {1.0f, 1.0f, 1.0f, 0.90f}},
            {1.00f, {1.0f, 1.0f, 1.0f, 1.00f}},
        };
        gtk_snapshot_append_linear_gradient(
            GTK_SNAPSHOT(snapshot), &fullRect, &hStart, &hEnd, hStops, G_N_ELEMENTS(hStops));
    }
    gtk_snapshot_pop(GTK_SNAPSHOT(snapshot));

    // Source: aspect-fill cropped article thumbnail on the right portion of the card
    gtk_snapshot_push_clip(GTK_SNAPSHOT(snapshot), &clipRect);
    gtk_snapshot_append_texture(GTK_SNAPSHOT(snapshot), self->texture, &drawRect);
    gtk_snapshot_pop(GTK_SNAPSHOT(snapshot));

    gtk_snapshot_pop(GTK_SNAPSHOT(snapshot)); // end inner mask
    gtk_snapshot_pop(GTK_SNAPSHOT(snapshot)); // end outer mask
}

static void faded_image_paintable_iface_init(GdkPaintableInterface* iface) {
    iface->snapshot = faded_image_snapshot;
}

static void bedrock_faded_image_paintable_finalize(GObject* obj) {
    auto* self = reinterpret_cast<BedrockFadedImagePaintable*>(obj);
    g_clear_object(&self->texture);
    G_OBJECT_CLASS(bedrock_faded_image_paintable_parent_class)->finalize(obj);
}

static void bedrock_faded_image_paintable_class_init(BedrockFadedImagePaintableClass* klass) {
    G_OBJECT_CLASS(klass)->finalize = bedrock_faded_image_paintable_finalize;
}

static void bedrock_faded_image_paintable_init(BedrockFadedImagePaintable* self) {
    self->texture = nullptr;
}

BedrockFadedImagePaintable* createFadedImagePaintable() {
    return static_cast<BedrockFadedImagePaintable*>(
        g_object_new(bedrock_faded_image_paintable_get_type(), nullptr));
}

void setFadedImageTexture(BedrockFadedImagePaintable* p, GdkTexture* tex) {
    if (!p) return;
    g_clear_object(&p->texture);
    if (tex) p->texture = GDK_TEXTURE(g_object_ref(tex));
    gdk_paintable_invalidate_contents(GDK_PAINTABLE(p));
}

} // namespace

NewsView::NewsView(AppContext& ctx) : m_ctx(ctx) {
    m_root = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);

    // Header
    GtkWidget* handle = gtk_window_handle_new();
    GtkWidget* header = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_widget_add_css_class(header, "view-header");

    GtkWidget* title = gtk_label_new("Minecraft News");
    gtk_widget_add_css_class(title, "view-title");
    gtk_widget_set_hexpand(title, TRUE);
    gtk_label_set_xalign(GTK_LABEL(title), 0.0f);
    gtk_box_append(GTK_BOX(header), title);

    GtkWidget* refreshBtn = IconManager::instance().makeButton("reload", 16);
    gtk_widget_set_tooltip_text(refreshBtn, "Refresh News");
    g_signal_connect(refreshBtn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer data) {
        static_cast<NewsView*>(data)->loadMore(true);
    }), this);
    gtk_box_append(GTK_BOX(header), refreshBtn);

    gtk_box_append(GTK_BOX(header), gtk_window_controls_new(GTK_PACK_END));
    gtk_window_handle_set_child(GTK_WINDOW_HANDLE(handle), header);
    gtk_box_append(GTK_BOX(m_root), handle);

    m_stack = gtk_stack_new();
    gtk_widget_set_vexpand(m_stack, TRUE);

    // Loading page
    GtkWidget* loadBox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_widget_set_valign(loadBox, GTK_ALIGN_CENTER);
    gtk_widget_set_halign(loadBox, GTK_ALIGN_CENTER);
    GtkWidget* spinner = makeCompatSpinner(36);
    gtk_box_append(GTK_BOX(loadBox), spinner);
    gtk_box_append(GTK_BOX(loadBox), gtk_label_new("Loading latest Minecraft articles…"));
    gtk_stack_add_named(GTK_STACK(m_stack), loadBox, "loading");

    // Articles page
    GtkWidget* scrolled = gtk_scrolled_window_new();
    GtkWidget* outer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 16);
    gtk_widget_set_margin_top(outer, 18);
    gtk_widget_set_margin_bottom(outer, 24);
    gtk_widget_set_margin_start(outer, 24);
    gtk_widget_set_margin_end(outer, 24);

    m_flowBox = gtk_flow_box_new();
    gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(m_flowBox), GTK_SELECTION_NONE);
    gtk_flow_box_set_column_spacing(GTK_FLOW_BOX(m_flowBox), 14);
    gtk_flow_box_set_row_spacing(GTK_FLOW_BOX(m_flowBox), 14);
    gtk_flow_box_set_min_children_per_line(GTK_FLOW_BOX(m_flowBox), 2);
    gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(m_flowBox), 3);
    gtk_flow_box_set_homogeneous(GTK_FLOW_BOX(m_flowBox), TRUE);
    gtk_box_append(GTK_BOX(outer), m_flowBox);

    m_loadMoreBtn = gtk_button_new_with_label("Load More Articles");
    gtk_widget_set_halign(m_loadMoreBtn, GTK_ALIGN_CENTER);
    g_signal_connect(m_loadMoreBtn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer data) {
        static_cast<NewsView*>(data)->loadMore(false);
    }), this);
    gtk_box_append(GTK_BOX(outer), m_loadMoreBtn);

    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scrolled), outer);
    gtk_stack_add_named(GTK_STACK(m_stack), scrolled, "list");

    // Offline / error page
    GtkWidget* errPage = adw_status_page_new();
    adw_status_page_set_icon_name(ADW_STATUS_PAGE(errPage), "network-offline-symbolic");
    adw_status_page_set_title(ADW_STATUS_PAGE(errPage), "News Unavailable");
    adw_status_page_set_description(ADW_STATUS_PAGE(errPage),
        "Could not fetch news from minecraft.net. Check your connection and try refreshing.");
    gtk_stack_add_named(GTK_STACK(m_stack), errPage, "offline");

    gtk_box_append(GTK_BOX(m_root), m_stack);
    loadMore(true);
}

NewsView::~NewsView() {
    *m_alive = false;
}

void NewsView::loadMore(bool reset) {
    if (m_loading) return;
    m_loading = true;
    gtk_widget_set_sensitive(m_loadMoreBtn, FALSE);

    if (reset) {
        m_page = 1;
        while (GtkWidget* child = gtk_widget_get_first_child(m_flowBox)) {
            gtk_flow_box_remove(GTK_FLOW_BOX(m_flowBox), child);
        }
        gtk_stack_set_visible_child_name(GTK_STACK(m_stack), "loading");
    }

    auto alive = m_alive;
    m_ctx.news.fetchPageAsync(m_page, [this, alive](bool ok, std::vector<NewsArticle> articles, const std::string&) {
        if (!*alive) return;
        m_loading = false;
        gtk_widget_set_sensitive(m_loadMoreBtn, TRUE);

        if (!ok || (articles.empty() && m_page == 1)) {
            if (m_page == 1) gtk_stack_set_visible_child_name(GTK_STACK(m_stack), "offline");
            return;
        }

        m_page++;
        for (const auto& art : articles) {
            GtkWidget* cardOverlay = gtk_overlay_new();
            gtk_widget_add_css_class(cardOverlay, "card");
            gtk_widget_add_css_class(cardOverlay, "news-card");
            gtk_widget_set_overflow(cardOverlay, GTK_OVERFLOW_HIDDEN);

            // Background layer: faded-edge artwork on the right side of the card
            BedrockFadedImagePaintable* faded = createFadedImagePaintable();
            GtkWidget* bgPic = gtk_picture_new_for_paintable(GDK_PAINTABLE(faded));
            gtk_picture_set_can_shrink(GTK_PICTURE(bgPic), TRUE);
            gtk_widget_set_hexpand(bgPic, TRUE);
            gtk_widget_set_vexpand(bgPic, TRUE);
            gtk_widget_set_can_target(bgPic, FALSE);
            gtk_overlay_set_child(GTK_OVERLAY(cardOverlay), bgPic);

            // Foreground content layer
            GtkWidget* card = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
            gtk_widget_add_css_class(card, "news-card-content");
            gtk_widget_set_hexpand(card, TRUE);
            gtk_widget_set_vexpand(card, TRUE);

            if (!art.category.empty()) {
                GtkWidget* cat = gtk_label_new(art.category.c_str());
                gtk_widget_add_css_class(cat, "status-pill");
                gtk_widget_set_halign(cat, GTK_ALIGN_START);
                gtk_box_append(GTK_BOX(card), cat);
            }

            GtkWidget* title = gtk_label_new(art.title.c_str());
            gtk_widget_add_css_class(title, "bento-title");
            gtk_label_set_wrap(GTK_LABEL(title), TRUE);
            gtk_label_set_xalign(GTK_LABEL(title), 0.0f);
            gtk_box_append(GTK_BOX(card), title);

            if (!art.summary.empty()) {
                GtkWidget* sub = gtk_label_new(art.summary.c_str());
                gtk_widget_add_css_class(sub, "bento-subtitle");
                gtk_label_set_wrap(GTK_LABEL(sub), TRUE);
                gtk_label_set_xalign(GTK_LABEL(sub), 0.0f);
                gtk_box_append(GTK_BOX(card), sub);
            }

            GtkWidget* spacer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
            gtk_widget_set_vexpand(spacer, TRUE);
            gtk_box_append(GTK_BOX(card), spacer);

            GtkWidget* openBtn = gtk_button_new_with_label("Read Article ↗");
            gtk_widget_add_css_class(openBtn, "flat");
            gtk_widget_add_css_class(openBtn, "bento-link");
            gtk_widget_set_halign(openBtn, GTK_ALIGN_START);
            auto* urlCopy = new std::string(art.url);
            g_object_set_data_full(G_OBJECT(openBtn), "article-url", urlCopy,
                                   [](gpointer p) { delete static_cast<std::string*>(p); });
            g_signal_connect(openBtn, "clicked", G_CALLBACK(+[](GtkButton* b, gpointer data) {
                auto* self = static_cast<NewsView*>(data);
                auto* u = static_cast<std::string*>(g_object_get_data(G_OBJECT(b), "article-url"));
                if (!u || u->empty()) return;
                GtkUriLauncher* launcher = gtk_uri_launcher_new(u->c_str());
                GtkWidget* root = GTK_WIDGET(gtk_widget_get_root(self->m_root));
                gtk_uri_launcher_launch(launcher, GTK_IS_WINDOW(root) ? GTK_WINDOW(root) : nullptr,
                                        nullptr, nullptr, nullptr);
                g_object_unref(launcher);
            }), this);
            gtk_box_append(GTK_BOX(card), openBtn);

            gtk_overlay_add_overlay(GTK_OVERLAY(cardOverlay), card);
            gtk_flow_box_append(GTK_FLOW_BOX(m_flowBox), cardOverlay);

            // Async fetch & cache article thumbnail
            if (!art.imageUrl.empty()) {
                g_object_ref(faded);
                m_ctx.news.fetchImageAsync(
                    art.imageUrl, m_ctx.paths.cacheDir(),
                    [faded, alive](bool imgOk, const std::string& localPath) {
                        if (*alive && imgOk && !localPath.empty()) {
                            GError* err = nullptr;
                            GdkTexture* tex = gdk_texture_new_from_filename(localPath.c_str(), &err);
                            if (tex) {
                                setFadedImageTexture(faded, tex);
                                g_object_unref(tex);
                            }
                            if (err) g_error_free(err);
                        }
                        g_object_unref(faded);
                    });
            }
            g_object_unref(faded);
        }

        gtk_stack_set_visible_child_name(GTK_STACK(m_stack), "list");
    });
}

} // namespace bedrock
