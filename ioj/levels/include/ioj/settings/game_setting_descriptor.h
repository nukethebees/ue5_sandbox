#pragma once

#include "ioj/settings/game_setting.h"
#include "ioj/settings/game_setting_availability_provider.h"
#include "ioj/settings/game_setting_category.h"
#include "ioj/settings/game_setting_device.h"
#include "ioj/settings/game_setting_option_provider.h"
#include "ioj/settings/game_setting_value_type.h"
#include "ioj/settings/setting_control_kind.h"

#include <string_view>

namespace ioj {
struct GameSettingDescriptor {
    GameSetting id;
    GameSettingCategory category;
    GameSettingValueType value_type;
    GameSettingDevice device;
    SettingControlKind control_kind;
    GameSettingOptionProvider options_provider;
    GameSettingAvailabilityProvider availability_provider;
    std::string_view label;
    std::string_view tooltip;
    double minimum;
    double maximum;
    double step;
    char const* custom_row;
};
} // namespace ioj
