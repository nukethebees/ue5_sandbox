#pragma once

#include "ioj/settings/game_setting_category_descriptor.h"
#include "ioj/settings/game_setting_descriptor.h"
#include "ioj/settings/game_settings_state.h"

#include <cassert>
#include <span>
#include <utility>

namespace ioj {
auto game_setting_category_descriptors() -> std::span<GameSettingCategoryDescriptor const>;
auto game_setting_descriptors() -> std::span<GameSettingDescriptor const>;
auto game_setting_descriptor(GameSetting id) -> GameSettingDescriptor const&;

auto visit_game_setting(GameSetting id,
                        auto operation,
                        GameSettingsState const& state,
                        auto const&... other_states) {
    switch (id) {
        case GameSetting::MasterVolume:
            return operation(state.audio.master_volume, other_states.audio.master_volume...);
        case GameSetting::MusicVolume:
            return operation(state.audio.music_volume, other_states.audio.music_volume...);
        case GameSetting::SfxVolume:
            return operation(state.audio.sfx_volume, other_states.audio.sfx_volume...);
        case GameSetting::UIVolume:
            return operation(state.audio.ui_volume, other_states.audio.ui_volume...);
        case GameSetting::MouseTurnSensitivity:
            return operation(state.controls.mouse_turn_sensitivity,
                             other_states.controls.mouse_turn_sensitivity...);
        case GameSetting::GamepadTurnSensitivity:
            return operation(state.controls.gamepad_turn_sensitivity,
                             other_states.controls.gamepad_turn_sensitivity...);
        case GameSetting::GamepadTurnDeadZone:
            return operation(state.controls.gamepad_turn_dead_zone,
                             other_states.controls.gamepad_turn_dead_zone...);
        case GameSetting::InvertMousePitch:
            return operation(state.controls.invert_mouse_pitch,
                             other_states.controls.invert_mouse_pitch...);
        case GameSetting::InvertMouseYaw:
            return operation(state.controls.invert_mouse_yaw,
                             other_states.controls.invert_mouse_yaw...);
        case GameSetting::InvertGamepadPitch:
            return operation(state.controls.invert_gamepad_pitch,
                             other_states.controls.invert_gamepad_pitch...);
        case GameSetting::InvertGamepadYaw:
            return operation(state.controls.invert_gamepad_yaw,
                             other_states.controls.invert_gamepad_yaw...);
    }
    assert((false));
    std::unreachable();
}

auto set_game_setting_value(GameSettingsState& state, GameSetting id, bool value) -> bool;
auto set_game_setting_value(GameSettingsState& state, GameSetting id, float value) -> bool;
} // namespace ioj
