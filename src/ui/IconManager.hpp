#pragma once

#include <adwaita.h>
#include <gtk/gtk.h>
#include <string>
#include <unordered_map>
#include <vector>

namespace bedrock {

struct _BedrockIconPaintable;

class IconManager {
public:
    static IconManager& instance();

    void setPack(const std::string& pack);
    const std::string& pack() const { return m_pack; }

    GdkPaintable* createPaintable(const std::string& key, int pixelSize = 18);
    GtkWidget* makeImage(const std::string& key, int pixelSize = 18);
    GtkWidget* makeButton(const std::string& key, int pixelSize = 18);
    void setImageIcon(GtkImage* img, const std::string& key, int pixelSize = 18);
    void setMenuButtonIcon(GtkMenuButton* btn, const std::string& key, int pixelSize = 18);
    void setStatusPageIcon(AdwStatusPage* page, const std::string& key, int pixelSize = 48);

    // Internal helpers for BedrockIconPaintable
    GdkTexture* getTexture(const std::string& packName, const std::string& key);
    std::string fallbackSymbolicFor(const std::string& key) const;
    void registerPaintable(_BedrockIconPaintable* p);
    void unregisterPaintable(_BedrockIconPaintable* p);

private:
    IconManager();
    ~IconManager();

    std::string m_pack = "solar";
    std::unordered_map<std::string, GdkTexture*> m_textureCache;
    std::vector<_BedrockIconPaintable*> m_activePaintables;
};

inline GtkWidget* makeCompatSpinner(int size) {
#if ADW_CHECK_VERSION(1, 6, 0)
    GtkWidget* sp = adw_spinner_new();
    gtk_widget_set_size_request(sp, size, size);
    return sp;
#else
    GtkWidget* sp = gtk_spinner_new();
    gtk_spinner_start(GTK_SPINNER(sp));
    gtk_widget_set_size_request(sp, size, size);
    return sp;
#endif
}

} // namespace bedrock
