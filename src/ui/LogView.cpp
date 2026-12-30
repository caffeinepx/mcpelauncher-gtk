#include "ui/LogView.hpp"

#include "ui/IconManager.hpp"

#include <algorithm>
#include <cctype>
#include <fstream>

namespace bedrock {

namespace {

std::string lowerStr(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

} // namespace

LogView::LogView(AppContext& ctx) : m_ctx(ctx) {
    m_root = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);

    // Header
    GtkWidget* handle = gtk_window_handle_new();
    GtkWidget* header = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_widget_add_css_class(header, "view-header");

    GtkWidget* title = gtk_label_new("Game Log");
    gtk_widget_add_css_class(title, "view-title");
    gtk_box_append(GTK_BOX(header), title);

    m_statusPill = gtk_label_new("Idle");
    gtk_widget_add_css_class(m_statusPill, "status-pill");
    gtk_box_append(GTK_BOX(header), m_statusPill);

    GtkWidget* spacer = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_set_hexpand(spacer, TRUE);
    gtk_box_append(GTK_BOX(header), spacer);

    m_filterEntry = gtk_search_entry_new();
    gtk_widget_set_size_request(m_filterEntry, 200, -1);
    g_signal_connect(m_filterEntry, "search-changed", G_CALLBACK(+[](GtkSearchEntry*, gpointer data) {
        static_cast<LogView*>(data)->rebuildFilteredBuffer();
    }), this);
    gtk_box_append(GTK_BOX(header), m_filterEntry);

    m_autoScrollToggle = gtk_toggle_button_new_with_label("Auto-scroll");
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(m_autoScrollToggle), TRUE);
    gtk_box_append(GTK_BOX(header), m_autoScrollToggle);

    GtkWidget* copyBtn = IconManager::instance().makeButton("copy", 16);
    gtk_widget_set_tooltip_text(copyBtn, "Copy Log");
    g_signal_connect(copyBtn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer data) {
        static_cast<LogView*>(data)->copyToClipboard();
    }), this);
    gtk_box_append(GTK_BOX(header), copyBtn);

    GtkWidget* saveBtn = IconManager::instance().makeButton("save", 16);
    gtk_widget_set_tooltip_text(saveBtn, "Save Log…");
    g_signal_connect(saveBtn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer data) {
        static_cast<LogView*>(data)->saveToFile();
    }), this);
    gtk_box_append(GTK_BOX(header), saveBtn);

    GtkWidget* clearBtn = IconManager::instance().makeButton("clear", 16);
    gtk_widget_set_tooltip_text(clearBtn, "Clear Log");
    g_signal_connect(clearBtn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer data) {
        static_cast<LogView*>(data)->clear();
    }), this);
    gtk_box_append(GTK_BOX(header), clearBtn);

    gtk_box_append(GTK_BOX(header), gtk_window_controls_new(GTK_PACK_END));
    gtk_window_handle_set_child(GTK_WINDOW_HANDLE(handle), header);
    gtk_box_append(GTK_BOX(m_root), handle);

    // Log TextView
    GtkWidget* scrolled = gtk_scrolled_window_new();
    gtk_widget_set_vexpand(scrolled, TRUE);

    m_textView = gtk_text_view_new();
    gtk_text_view_set_editable(GTK_TEXT_VIEW(m_textView), FALSE);
    gtk_text_view_set_monospace(GTK_TEXT_VIEW(m_textView), TRUE);
    gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(m_textView), GTK_WRAP_WORD_CHAR);
    gtk_widget_add_css_class(m_textView, "log-textview");

    m_buffer = gtk_text_view_get_buffer(GTK_TEXT_VIEW(m_textView));
    gtk_text_buffer_create_tag(m_buffer, "err", "foreground", "#ff7b63", nullptr);
    gtk_text_buffer_create_tag(m_buffer, "warn", "foreground", "#f9f06b", nullptr);
    gtk_text_buffer_create_tag(m_buffer, "info", "foreground", "#8ff0a4", nullptr);

    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scrolled), m_textView);
    gtk_box_append(GTK_BOX(m_root), scrolled);
}

void LogView::appendLine(const std::string& line) {
    std::string filter = lowerStr(gtk_editable_get_text(GTK_EDITABLE(m_filterEntry)));
    if (!filter.empty() && lowerStr(line).find(filter) == std::string::npos) {
        return;
    }

    GtkTextIter end;
    gtk_text_buffer_get_end_iter(m_buffer, &end);
    std::string withNl = line + "\n";

    std::string low = lowerStr(line);
    const char* tag = nullptr;
    if (low.find("error") != std::string::npos || low.find("fatal") != std::string::npos ||
        low.find("segfault") != std::string::npos) {
        tag = "err";
    } else if (low.find("warn") != std::string::npos) {
        tag = "warn";
    } else if (low.find("[bedrock gtk]") != std::string::npos) {
        tag = "info";
    }

    if (tag) {
        gtk_text_buffer_insert_with_tags_by_name(m_buffer, &end, withNl.c_str(), -1, tag, nullptr);
    } else {
        gtk_text_buffer_insert(m_buffer, &end, withNl.c_str(), -1);
    }

    if (gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(m_autoScrollToggle))) {
        gtk_text_buffer_get_end_iter(m_buffer, &end);
        GtkTextMark* mark = gtk_text_buffer_get_insert(m_buffer);
        gtk_text_buffer_place_cursor(m_buffer, &end);
        gtk_text_view_scroll_to_mark(GTK_TEXT_VIEW(m_textView), mark, 0.0, FALSE, 0.0, 1.0);
    }
}

void LogView::rebuildFilteredBuffer() {
    gtk_text_buffer_set_text(m_buffer, "", 0);
    for (const auto& line : m_ctx.launcher.logBuffer()) {
        appendLine(line);
    }
}

void LogView::setRunningState(bool running, int exitCode) {
    if (running) {
        gtk_label_set_text(GTK_LABEL(m_statusPill), "Running");
        gtk_widget_add_css_class(m_statusPill, "status-pill-accent");
    } else if (exitCode != 0) {
        gtk_label_set_text(GTK_LABEL(m_statusPill), ("Exited (" + std::to_string(exitCode) + ")").c_str());
        gtk_widget_remove_css_class(m_statusPill, "status-pill-accent");
    } else {
        gtk_label_set_text(GTK_LABEL(m_statusPill), "Idle");
        gtk_widget_remove_css_class(m_statusPill, "status-pill-accent");
    }
}

void LogView::clear() {
    m_ctx.launcher.clearLog();
    gtk_text_buffer_set_text(m_buffer, "", 0);
}

void LogView::copyToClipboard() {
    GtkTextIter start, end;
    gtk_text_buffer_get_bounds(m_buffer, &start, &end);
    char* text = gtk_text_buffer_get_text(m_buffer, &start, &end, FALSE);
    if (text) {
        GdkClipboard* cb = gdk_display_get_clipboard(gdk_display_get_default());
        gdk_clipboard_set_text(cb, text);
        g_free(text);
        if (m_ctx.showToast) m_ctx.showToast("Game log copied to clipboard.");
    }
}

void LogView::saveToFile() {
    GtkFileDialog* dialog = gtk_file_dialog_new();
    gtk_file_dialog_set_title(dialog, "Save Game Log");
    gtk_file_dialog_set_initial_name(dialog, "bedrock-game.log");
    GtkWidget* root = GTK_WIDGET(gtk_widget_get_root(m_root));

    gtk_file_dialog_save(
        dialog, GTK_IS_WINDOW(root) ? GTK_WINDOW(root) : nullptr, nullptr,
        [](GObject* src, GAsyncResult* res, gpointer data) {
            auto* self = static_cast<LogView*>(data);
            GError* err = nullptr;
            GFile* file = gtk_file_dialog_save_finish(GTK_FILE_DIALOG(src), res, &err);
            if (err || !file) {
                if (err) g_error_free(err);
                return;
            }
            if (char* p = g_file_get_path(file)) {
                GtkTextIter s, e;
                gtk_text_buffer_get_bounds(self->m_buffer, &s, &e);
                char* text = gtk_text_buffer_get_text(self->m_buffer, &s, &e, FALSE);
                std::ofstream out(p);
                if (text && out.is_open()) {
                    out << text;
                    if (self->m_ctx.showToast) self->m_ctx.showToast("Saved log to " + std::string(p));
                }
                g_free(text);
                g_free(p);
            }
            g_object_unref(file);
        },
        this);
    g_object_unref(dialog);
}

} // namespace bedrock
