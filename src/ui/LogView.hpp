#pragma once

#include "ui/AppContext.hpp"
#include <gtk/gtk.h>
#include <string>

namespace bedrock {

class LogView {
public:
    explicit LogView(AppContext& ctx);
    GtkWidget* widget() const { return m_root; }

    void appendLine(const std::string& line);
    void setRunningState(bool running, int exitCode);
    void clear();

private:
    void rebuildFilteredBuffer();
    void copyToClipboard();
    void saveToFile();

    AppContext& m_ctx;
    GtkWidget* m_root = nullptr;
    GtkWidget* m_statusPill = nullptr;
    GtkWidget* m_filterEntry = nullptr;
    GtkWidget* m_autoScrollToggle = nullptr;
    GtkWidget* m_textView = nullptr;
    GtkTextBuffer* m_buffer = nullptr;
};

} // namespace bedrock
