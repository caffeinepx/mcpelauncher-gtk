#pragma once

#include "ui/AppContext.hpp"
#include <adwaita.h>
#include <gtk/gtk.h>
#include <memory>

namespace bedrock {

class NewsView {
public:
    explicit NewsView(AppContext& ctx);
    ~NewsView();
    GtkWidget* widget() const { return m_root; }

    void loadMore(bool reset = false);

private:
    AppContext& m_ctx;
    GtkWidget* m_root = nullptr;
    GtkWidget* m_flowBox = nullptr;
    GtkWidget* m_stack = nullptr;
    GtkWidget* m_loadMoreBtn = nullptr;
    int m_page = 1;
    bool m_loading = false;
    std::shared_ptr<bool> m_alive = std::make_shared<bool>(true);
};

} // namespace bedrock
