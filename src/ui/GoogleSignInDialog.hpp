#pragma once

#include "ui/AppContext.hpp"
#include <adwaita.h>
#include <functional>

namespace bedrock {

class GoogleSignInDialog {
public:
    static void present(GtkWidget* parent,
                        AppContext& ctx,
                        std::function<void()> onSuccess);
};

} // namespace bedrock
