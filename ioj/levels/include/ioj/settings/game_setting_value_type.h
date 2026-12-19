#pragma once

#include "ioj/enum_strings.h"
#include "ioj/settings/game_anti_aliasing_method.h"
#include "ioj/settings/game_graphics_preset.h"
#include "ioj/settings/game_quality_level.h"
#include "ioj/settings/game_window_mode.h"
#include "ioj/settings/screen_resolution.h"

#include <array>
#include <cstdint>
#include <type_traits>

namespace ioj {
enum class GameSettingValueType : std::uint8_t {
    IntPoint,
    GameWindowMode,
    Bool,
    Float32,
    GameGraphicsPreset,
    GameQualityLevel,
    GameAntiAliasingMethod,
};

constexpr auto game_setting_value_type(std::type_identity<ScreenResolution>)
    -> GameSettingValueType {
    return GameSettingValueType::IntPoint;
}

constexpr auto game_setting_value_type(std::type_identity<GameWindowMode>) -> GameSettingValueType {
    return GameSettingValueType::GameWindowMode;
}

constexpr auto game_setting_value_type(std::type_identity<bool>) -> GameSettingValueType {
    return GameSettingValueType::Bool;
}

constexpr auto game_setting_value_type(std::type_identity<float>) -> GameSettingValueType {
    return GameSettingValueType::Float32;
}

constexpr auto game_setting_value_type(std::type_identity<GameGraphicsPreset>)
    -> GameSettingValueType {
    return GameSettingValueType::GameGraphicsPreset;
}

constexpr auto game_setting_value_type(std::type_identity<GameQualityLevel>)
    -> GameSettingValueType {
    return GameSettingValueType::GameQualityLevel;
}

constexpr auto game_setting_value_type(std::type_identity<GameAntiAliasingMethod>)
    -> GameSettingValueType {
    return GameSettingValueType::GameAntiAliasingMethod;
}

template <>
inline constexpr auto enum_strings<GameSettingValueType, Name>{
    PackedStrings{
        "IntPoint\000GameWindowMode\000Bool\000Float32\000GameGraphicsPreset\000GameQualityLevel"
        "\000GameAntiAliasingMethod",
        std::array<std::uint8_t, 8>{0, 9, 24, 29, 37, 56, 73, 96},
    },
};
} // namespace ioj
