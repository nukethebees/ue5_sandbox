#include "ioj/settings/game_settings.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace ioj {
namespace {
std::array<GameSettingCategoryDescriptor, 4> const category_descriptors{
    {
        {GameSettingCategory::Gameplay, "Gameplay"},
        {GameSettingCategory::Audio, "Audio"},
        {GameSettingCategory::Controls, "Controls"},
        {GameSettingCategory::Accessibility, "Accessibility"},
    },
};

std::array<GameSettingDescriptor, 11> const descriptors{
    {
        {
            GameSetting::MasterVolume,
            GameSettingCategory::Audio,
            GameSettingValueType::Float32,
            GameSettingDevice::Shared,
            SettingControlKind::FloatRange,
            "Master Volume",
            "",
            0.0,
            1.0,
            0.01,
            "",
        },
        {
            GameSetting::MusicVolume,
            GameSettingCategory::Audio,
            GameSettingValueType::Float32,
            GameSettingDevice::Shared,
            SettingControlKind::FloatRange,
            "Music Volume",
            "",
            0.0,
            1.0,
            0.01,
            "",
        },
        {
            GameSetting::SfxVolume,
            GameSettingCategory::Audio,
            GameSettingValueType::Float32,
            GameSettingDevice::Shared,
            SettingControlKind::FloatRange,
            "SFX Volume",
            "",
            0.0,
            1.0,
            0.01,
            "",
        },
        {
            GameSetting::UIVolume,
            GameSettingCategory::Audio,
            GameSettingValueType::Float32,
            GameSettingDevice::Shared,
            SettingControlKind::FloatRange,
            "UI Volume",
            "",
            0.0,
            1.0,
            0.01,
            "",
        },
        {
            GameSetting::MouseTurnSensitivity,
            GameSettingCategory::Controls,
            GameSettingValueType::Float32,
            GameSettingDevice::KeyboardMouse,
            SettingControlKind::FloatRange,
            "Mouse Sensitivity",
            "Mouse virtual-stick sensitivity multiplier. 1.0 reaches full deflection after 400 "
            "mouse counts.",
            0.01,
            2.0,
            0.01,
            "",
        },
        {
            GameSetting::GamepadTurnSensitivity,
            GameSettingCategory::Controls,
            GameSettingValueType::Float32,
            GameSettingDevice::Controller,
            SettingControlKind::FloatRange,
            "Controller Sensitivity",
            "Controller turning sensitivity.",
            0.25,
            2.0,
            0.05,
            "",
        },
        {
            GameSetting::GamepadTurnDeadZone,
            GameSettingCategory::Controls,
            GameSettingValueType::Float32,
            GameSettingDevice::Controller,
            SettingControlKind::FloatRange,
            "Turn Stick Dead Zone",
            "Inner dead zone for the stick controlling turning or aiming.",
            0.0,
            0.5,
            0.01,
            "",
        },
        {
            GameSetting::InvertMousePitch,
            GameSettingCategory::Controls,
            GameSettingValueType::Bool,
            GameSettingDevice::KeyboardMouse,
            SettingControlKind::Toggle,
            "Invert Mouse Pitch",
            "Reverse mouse pitch. Independent of controller inversion.",
            0.0,
            0.0,
            0.0,
            "",
        },
        {
            GameSetting::InvertMouseYaw,
            GameSettingCategory::Controls,
            GameSettingValueType::Bool,
            GameSettingDevice::KeyboardMouse,
            SettingControlKind::Toggle,
            "Invert Mouse Yaw",
            "Reverse mouse yaw. Independent of controller inversion.",
            0.0,
            0.0,
            0.0,
            "",
        },
        {
            GameSetting::InvertGamepadPitch,
            GameSettingCategory::Controls,
            GameSettingValueType::Bool,
            GameSettingDevice::Controller,
            SettingControlKind::Toggle,
            "Invert Controller Pitch",
            "Reverse controller pitch. Off: stick up pitches up. On: stick up pitches down.",
            0.0,
            0.0,
            0.0,
            "",
        },
        {
            GameSetting::InvertGamepadYaw,
            GameSettingCategory::Controls,
            GameSettingValueType::Bool,
            GameSettingDevice::Controller,
            SettingControlKind::Toggle,
            "Invert Controller Yaw",
            "Reverse controller yaw, regardless of which stick is bound.",
            0.0,
            0.0,
            0.0,
            "",
        },
    },
};
} // namespace

auto game_setting_category_descriptors() -> std::span<GameSettingCategoryDescriptor const> {
    return category_descriptors;
}

auto game_setting_descriptors() -> std::span<GameSettingDescriptor const> {
    return descriptors;
}

auto game_setting_descriptor(GameSetting id) -> GameSettingDescriptor const& {
    return descriptors[static_cast<std::size_t>(id)];
}

auto set_game_setting_value(GameSettingsState& state, GameSetting id, bool value) -> bool {
    switch (id) {
        case GameSetting::InvertMousePitch:
            state.controls.invert_mouse_pitch = value;
            return true;
        case GameSetting::InvertMouseYaw:
            state.controls.invert_mouse_yaw = value;
            return true;
        case GameSetting::InvertGamepadPitch:
            state.controls.invert_gamepad_pitch = value;
            return true;
        case GameSetting::InvertGamepadYaw:
            state.controls.invert_gamepad_yaw = value;
            return true;
        default:
            return false;
    }
}

auto set_game_setting_value(GameSettingsState& state, GameSetting id, float value) -> bool {
    switch (id) {
        case GameSetting::MasterVolume:
            state.audio.master_volume = value;
            return true;
        case GameSetting::MusicVolume:
            state.audio.music_volume = value;
            return true;
        case GameSetting::SfxVolume:
            state.audio.sfx_volume = value;
            return true;
        case GameSetting::UIVolume:
            state.audio.ui_volume = value;
            return true;
        case GameSetting::MouseTurnSensitivity:
            state.controls.mouse_turn_sensitivity = value;
            return true;
        case GameSetting::GamepadTurnSensitivity:
            state.controls.gamepad_turn_sensitivity = value;
            return true;
        case GameSetting::GamepadTurnDeadZone:
            state.controls.gamepad_turn_dead_zone = value;
            return true;
        default:
            return false;
    }
}

} // namespace ioj
