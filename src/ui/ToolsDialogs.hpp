#pragma once

#include "ui/AppContext.hpp"
#include <adwaita.h>
#include <gtk/gtk.h>

namespace bedrock {

class TroubleshooterDialog {
public:
    static void present(GtkWidget* parent, AppContext& ctx);
};

class GamepadToolDialog {
public:
    static void present(GtkWidget* parent, AppContext& ctx);
};

} // namespace bedrock
