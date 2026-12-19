#pragma once

#include "ioj/settings/game_setting_category.h"

#include <string_view>

namespace ioj {
struct GameSettingCategoryDescriptor {
    GameSettingCategory id;
    std::string_view label;
};
} // namespace ioj
