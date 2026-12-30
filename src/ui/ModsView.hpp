#pragma once

#include "ui/AppContext.hpp"
#include <adwaita.h>
#include <gtk/gtk.h>
#include <vector>

namespace bedrock {

class ModsView {
public:
    explicit ModsView(AppContext& ctx);
    GtkWidget* widget() const { return m_root; }

    void refresh();

private:
    GtkWidget* buildBrowsePage();
    GtkWidget* buildInstalledPage();
    GtkWidget* buildFaqPage();

    void fetchCatalog();
    void rebuildBrowseList();
    void rebuildInstalledList();
    void openModDetailDialog(const RemoteMod& mod);
    void triggerInstallLocalMod();

    AppContext& m_ctx;
    GtkWidget* m_root = nullptr;
    GtkWidget* m_innerStack = nullptr;

    // Browse tab
    GtkWidget* m_browseSearch = nullptr;
    GtkWidget* m_browseStack = nullptr;
    GtkWidget* m_browseListBox = nullptr;
    std::vector<RemoteMod> m_remoteMods;
    bool m_catalogFetched = false;

    // Installed tab
    GtkWidget* m_installedSearch = nullptr;
    GtkWidget* m_installedStack = nullptr;
    GtkWidget* m_installedListBox = nullptr;
};

} // namespace bedrock
