#pragma once

#include "ui/AppContext.hpp"
#include <adwaita.h>
#include <functional>

namespace bedrock {

class ProfileEditDialog {
public:
    static void present(GtkWidget* parent,
                        AppContext& ctx,
                        const Profile* existing,
                        bool isNew,
                        std::function<void()> onSaved);
};

} // namespace bedrock
