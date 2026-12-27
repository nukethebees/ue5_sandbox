#pragma once

#include <cstdint>
#include <type_traits>

namespace ioj {
enum class GameSettingValueType : std::uint8_t {
    Bool,
    Float32,
};

constexpr auto game_setting_value_type(std::type_identity<bool>) -> GameSettingValueType {
    return GameSettingValueType::Bool;
}

constexpr auto game_setting_value_type(std::type_identity<float>) -> GameSettingValueType {
    return GameSettingValueType::Float32;
}

} // namespace ioj
