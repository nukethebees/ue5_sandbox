#pragma once

#include "ioj/settings/game_anti_aliasing_method.h"
#include "ioj/settings/game_graphics_preset.h"
#include "ioj/settings/game_quality_level.h"
#include "ioj/settings/game_setting_category_descriptor.h"
#include "ioj/settings/game_setting_descriptor.h"
#include "ioj/settings/game_settings_state.h"
#include "ioj/settings/game_window_mode.h"
#include "ioj/settings/screen_resolution.h"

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
        case GameSetting::Resolution:
            return operation(state.video.resolution, other_states.video.resolution...);
        case GameSetting::WindowMode:
            return operation(state.video.window_mode, other_states.video.window_mode...);
        case GameSetting::VSync:
            return operation(state.video.bit_options.vsync(),
                             other_states.video.bit_options.vsync()...);
        case GameSetting::FrameRateLimit:
            return operation(state.video.frame_rate_limit, other_states.video.frame_rate_limit...);
        case GameSetting::ResolutionScale:
            return operation(state.video.resolution_scale, other_states.video.resolution_scale...);
        case GameSetting::OverallQuality:
            return operation(state.video.overall_quality, other_states.video.overall_quality...);
        case GameSetting::ViewDistanceQuality:
            return operation(state.video.view_distance_quality,
                             other_states.video.view_distance_quality...);
        case GameSetting::AAMethod:
            return operation(state.video.aa_method, other_states.video.aa_method...);
        case GameSetting::AAQuality:
            return operation(state.video.aa_quality, other_states.video.aa_quality...);
        case GameSetting::ShadowQuality:
            return operation(state.video.shadow_quality, other_states.video.shadow_quality...);
        case GameSetting::GlobalIlluminationQuality:
            return operation(state.video.global_illumination_quality,
                             other_states.video.global_illumination_quality...);
        case GameSetting::ReflectionsQuality:
            return operation(state.video.reflections_quality,
                             other_states.video.reflections_quality...);
        case GameSetting::PostProcessingQuality:
            return operation(state.video.post_processing_quality,
                             other_states.video.post_processing_quality...);
        case GameSetting::TextureQuality:
            return operation(state.video.texture_quality, other_states.video.texture_quality...);
        case GameSetting::EffectsQuality:
            return operation(state.video.effects_quality, other_states.video.effects_quality...);
        case GameSetting::ShadingQuality:
            return operation(state.video.shading_quality, other_states.video.shading_quality...);
        case GameSetting::Bloom:
            return operation(state.video.bit_options.bloom(),
                             other_states.video.bit_options.bloom()...);
        case GameSetting::MotionBlur:
            return operation(state.video.bit_options.motion_blur(),
                             other_states.video.bit_options.motion_blur()...);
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
            return operation(state.controls.bit_options.invert_mouse_pitch(),
                             other_states.controls.bit_options.invert_mouse_pitch()...);
        case GameSetting::InvertMouseYaw:
            return operation(state.controls.bit_options.invert_mouse_yaw(),
                             other_states.controls.bit_options.invert_mouse_yaw()...);
        case GameSetting::InvertGamepadPitch:
            return operation(state.controls.bit_options.invert_gamepad_pitch(),
                             other_states.controls.bit_options.invert_gamepad_pitch()...);
        case GameSetting::InvertGamepadYaw:
            return operation(state.controls.bit_options.invert_gamepad_yaw(),
                             other_states.controls.bit_options.invert_gamepad_yaw()...);
    }
    assert((false));
    std::unreachable();
}

auto set_game_setting_value(GameSettingsState& state, GameSetting id, ScreenResolution value)
    -> bool;
auto set_game_setting_value(GameSettingsState& state, GameSetting id, GameWindowMode value) -> bool;
auto set_game_setting_value(GameSettingsState& state, GameSetting id, bool value) -> bool;
auto set_game_setting_value(GameSettingsState& state, GameSetting id, float value) -> bool;
auto set_game_setting_value(GameSettingsState& state, GameSetting id, GameGraphicsPreset value)
    -> bool;
auto set_game_setting_value(GameSettingsState& state, GameSetting id, GameQualityLevel value)
    -> bool;
auto set_game_setting_value(GameSettingsState& state, GameSetting id, GameAntiAliasingMethod value)
    -> bool;

} // namespace ioj
