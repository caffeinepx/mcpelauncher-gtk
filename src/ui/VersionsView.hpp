#pragma once

#include "ui/AppContext.hpp"
#include <adwaita.h>
#include <gtk/gtk.h>
#include <string>
#include <vector>

namespace bedrock {

class VersionsView {
public:
    explicit VersionsView(AppContext& ctx);
    GtkWidget* widget() const { return m_root; }

    void refresh();

private:
    void rebuildInstalledList();
    void rebuildRemoteList();
    void fetchRemoteCatalog();
    GtkWidget* buildRemoteVersionRow(const RemoteVersion& rv);

    AppContext& m_ctx;
    GtkWidget* m_root = nullptr;
    GtkWidget* m_installedList = nullptr;
    GtkWidget* m_signInBanner = nullptr;
    GtkWidget* m_searchEntry = nullptr;
    GtkWidget* m_showBetaCheck = nullptr;
    GtkWidget* m_catalogHeader = nullptr;
    GtkWidget* m_remoteList = nullptr;
    GtkWidget* m_downloadProgressBox = nullptr;
    GtkWidget* m_downloadProgressBar = nullptr;
    GtkWidget* m_downloadStatusLabel = nullptr;

    std::vector<RemoteVersion> m_remoteCatalog;
    bool m_remoteFetched = false;
};

} // namespace bedrock
