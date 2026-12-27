#pragma once

#include <cstdint>

namespace ioj {
enum class GameSetting : std::uint8_t {
    MasterVolume,
    MusicVolume,
    SfxVolume,
    UIVolume,
    MouseTurnSensitivity,
    GamepadTurnSensitivity,
    GamepadTurnDeadZone,
    InvertMousePitch,
    InvertMouseYaw,
    InvertGamepadPitch,
    InvertGamepadYaw,
};
} // namespace ioj
