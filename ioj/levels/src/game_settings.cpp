#include "ioj/settings/game_settings.h"

#include "ioj/settings/game_anti_aliasing_method.h"
#include "ioj/settings/game_graphics_preset.h"
#include "ioj/settings/game_quality_level.h"
#include "ioj/settings/game_window_mode.h"
#include "ioj/settings/screen_resolution.h"
#include <ioj/members.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace ioj {
namespace {
std::array<GameSettingCategoryDescriptor, 5> const category_descriptors{
    {
        {GameSettingCategory::Video, "Video"},
        {GameSettingCategory::Gameplay, "Gameplay"},
        {GameSettingCategory::Audio, "Audio"},
        {GameSettingCategory::Controls, "Controls"},
        {GameSettingCategory::Accessibility, "Accessibility"},
    },
};

std::array<GameSettingDescriptor, 29> const descriptors{
    {
        {
            GameSetting::Resolution,
            GameSettingCategory::Video,
            GameSettingValueType::IntPoint,
            GameSettingDevice::Shared,
            SettingControlKind::Choice,
            GameSettingOptionProvider::SupportedResolutions,
            GameSettingAvailabilityProvider::Always,
            "Resolution",
            "Display resolution.",
            0.0,
            0.0,
            0.0,
            "",
        },
        {
            GameSetting::WindowMode,
            GameSettingCategory::Video,
            GameSettingValueType::GameWindowMode,
            GameSettingDevice::Shared,
            SettingControlKind::Choice,
            GameSettingOptionProvider::WindowModes,
            GameSettingAvailabilityProvider::Always,
            "Window Mode",
            "",
            0.0,
            0.0,
            0.0,
            "",
        },
        {
            GameSetting::VSync,
            GameSettingCategory::Video,
            GameSettingValueType::Bool,
            GameSettingDevice::Shared,
            SettingControlKind::Toggle,
            GameSettingOptionProvider::None,
            GameSettingAvailabilityProvider::Always,
            "VSync",
            "",
            0.0,
            0.0,
            0.0,
            "",
        },
        {
            GameSetting::FrameRateLimit,
            GameSettingCategory::Video,
            GameSettingValueType::Float32,
            GameSettingDevice::Shared,
            SettingControlKind::Choice,
            GameSettingOptionProvider::FrameRateLimits,
            GameSettingAvailabilityProvider::Always,
            "Frame Rate Limit",
            "",
            0.0,
            0.0,
            0.0,
            "",
        },
        {
            GameSetting::ResolutionScale,
            GameSettingCategory::Video,
            GameSettingValueType::Float32,
            GameSettingDevice::Shared,
            SettingControlKind::FloatRange,
            GameSettingOptionProvider::None,
            GameSettingAvailabilityProvider::Always,
            "Resolution Scale",
            "Internal rendering resolution as a percentage of the display resolution.",
            50.0,
            100.0,
            1.0,
            "",
        },
        {
            GameSetting::OverallQuality,
            GameSettingCategory::Video,
            GameSettingValueType::GameGraphicsPreset,
            GameSettingDevice::Shared,
            SettingControlKind::Choice,
            GameSettingOptionProvider::GraphicsPresets,
            GameSettingAvailabilityProvider::Always,
            "Overall Quality",
            "Set the player-facing graphics quality groups together. Resolution scale, "
            "anti-aliasing method, bloom, and motion blur remain independent.",
            0.0,
            0.0,
            0.0,
            "",
        },
        {
            GameSetting::ViewDistanceQuality,
            GameSettingCategory::Video,
            GameSettingValueType::GameQualityLevel,
            GameSettingDevice::Shared,
            SettingControlKind::Choice,
            GameSettingOptionProvider::QualityLevels,
            GameSettingAvailabilityProvider::Always,
            "View Distance Quality",
            "Controls how far detailed objects remain visible.",
            0.0,
            0.0,
            0.0,
            "",
        },
        {
            GameSetting::AAMethod,
            GameSettingCategory::Video,
            GameSettingValueType::GameAntiAliasingMethod,
            GameSettingDevice::Shared,
            SettingControlKind::Choice,
            GameSettingOptionProvider::AAMethods,
            GameSettingAvailabilityProvider::Always,
            "Anti-Aliasing Method",
            "Select the technique used to smooth jagged edges.",
            0.0,
            0.0,
            0.0,
            "",
        },
        {
            GameSetting::AAQuality,
            GameSettingCategory::Video,
            GameSettingValueType::GameQualityLevel,
            GameSettingDevice::Shared,
            SettingControlKind::Choice,
            GameSettingOptionProvider::QualityLevels,
            GameSettingAvailabilityProvider::AAQuality,
            "Anti-Aliasing Quality",
            "Controls the quality of the selected anti-aliasing method.",
            0.0,
            0.0,
            0.0,
            "",
        },
        {
            GameSetting::ShadowQuality,
            GameSettingCategory::Video,
            GameSettingValueType::GameQualityLevel,
            GameSettingDevice::Shared,
            SettingControlKind::Choice,
            GameSettingOptionProvider::QualityLevels,
            GameSettingAvailabilityProvider::Always,
            "Shadow Quality",
            "Controls shadow resolution and rendering distance.",
            0.0,
            0.0,
            0.0,
            "",
        },
        {
            GameSetting::GlobalIlluminationQuality,
            GameSettingCategory::Video,
            GameSettingValueType::GameQualityLevel,
            GameSettingDevice::Shared,
            SettingControlKind::Choice,
            GameSettingOptionProvider::QualityLevels,
            GameSettingAvailabilityProvider::Always,
            "Global Illumination Quality",
            "Controls indirect lighting quality.",
            0.0,
            0.0,
            0.0,
            "",
        },
        {
            GameSetting::ReflectionsQuality,
            GameSettingCategory::Video,
            GameSettingValueType::GameQualityLevel,
            GameSettingDevice::Shared,
            SettingControlKind::Choice,
            GameSettingOptionProvider::QualityLevels,
            GameSettingAvailabilityProvider::Always,
            "Reflections Quality",
            "Controls reflection detail and accuracy.",
            0.0,
            0.0,
            0.0,
            "",
        },
        {
            GameSetting::PostProcessingQuality,
            GameSettingCategory::Video,
            GameSettingValueType::GameQualityLevel,
            GameSettingDevice::Shared,
            SettingControlKind::Choice,
            GameSettingOptionProvider::QualityLevels,
            GameSettingAvailabilityProvider::Always,
            "Post Processing Quality",
            "Controls the quality of screen-space visual effects.",
            0.0,
            0.0,
            0.0,
            "",
        },
        {
            GameSetting::TextureQuality,
            GameSettingCategory::Video,
            GameSettingValueType::GameQualityLevel,
            GameSettingDevice::Shared,
            SettingControlKind::Choice,
            GameSettingOptionProvider::QualityLevels,
            GameSettingAvailabilityProvider::Always,
            "Texture Quality",
            "Controls texture detail and streaming quality.",
            0.0,
            0.0,
            0.0,
            "",
        },
        {
            GameSetting::EffectsQuality,
            GameSettingCategory::Video,
            GameSettingValueType::GameQualityLevel,
            GameSettingDevice::Shared,
            SettingControlKind::Choice,
            GameSettingOptionProvider::QualityLevels,
            GameSettingAvailabilityProvider::Always,
            "Effects Quality",
            "Controls particle and visual-effects quality.",
            0.0,
            0.0,
            0.0,
            "",
        },
        {
            GameSetting::ShadingQuality,
            GameSettingCategory::Video,
            GameSettingValueType::GameQualityLevel,
            GameSettingDevice::Shared,
            SettingControlKind::Choice,
            GameSettingOptionProvider::QualityLevels,
            GameSettingAvailabilityProvider::Always,
            "Shading Quality",
            "Controls material and lighting shading quality.",
            0.0,
            0.0,
            0.0,
            "",
        },
        {
            GameSetting::Bloom,
            GameSettingCategory::Video,
            GameSettingValueType::Bool,
            GameSettingDevice::Shared,
            SettingControlKind::Toggle,
            GameSettingOptionProvider::None,
            GameSettingAvailabilityProvider::Always,
            "Bloom",
            "Allow bright areas to glow.",
            0.0,
            0.0,
            0.0,
            "",
        },
        {
            GameSetting::MotionBlur,
            GameSettingCategory::Video,
            GameSettingValueType::Bool,
            GameSettingDevice::Shared,
            SettingControlKind::Toggle,
            GameSettingOptionProvider::None,
            GameSettingAvailabilityProvider::Always,
            "Motion Blur",
            "Blur moving objects and camera motion.",
            0.0,
            0.0,
            0.0,
            "",
        },
        {
            GameSetting::MasterVolume,
            GameSettingCategory::Audio,
            GameSettingValueType::Float32,
            GameSettingDevice::Shared,
            SettingControlKind::FloatRange,
            GameSettingOptionProvider::None,
            GameSettingAvailabilityProvider::Always,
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
            GameSettingOptionProvider::None,
            GameSettingAvailabilityProvider::Always,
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
            GameSettingOptionProvider::None,
            GameSettingAvailabilityProvider::Always,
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
            GameSettingOptionProvider::None,
            GameSettingAvailabilityProvider::Always,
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
            GameSettingOptionProvider::None,
            GameSettingAvailabilityProvider::Always,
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
            GameSettingOptionProvider::None,
            GameSettingAvailabilityProvider::Always,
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
            GameSettingOptionProvider::None,
            GameSettingAvailabilityProvider::Always,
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
            GameSettingOptionProvider::None,
            GameSettingAvailabilityProvider::Always,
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
            GameSettingOptionProvider::None,
            GameSettingAvailabilityProvider::Always,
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
            GameSettingOptionProvider::None,
            GameSettingAvailabilityProvider::Always,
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
            GameSettingOptionProvider::None,
            GameSettingAvailabilityProvider::Always,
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

auto set_game_setting_value(GameSettingsState& state, GameSetting id, ScreenResolution value)
    -> bool {
    switch (id) {
        case GameSetting::Resolution:
            state.video.resolution = value;
            return true;
        default:
            return false;
    }
}

auto set_game_setting_value(GameSettingsState& state, GameSetting id, GameWindowMode value)
    -> bool {
    switch (id) {
        case GameSetting::WindowMode:
            state.video.window_mode = value;
            return true;
        default:
            return false;
    }
}

auto set_game_setting_value(GameSettingsState& state, GameSetting id, bool value) -> bool {
    switch (id) {
        case GameSetting::VSync:
            state.video.vsync = value;
            return true;
        case GameSetting::Bloom:
            state.video.bloom = value;
            return true;
        case GameSetting::MotionBlur:
            state.video.motion_blur = value;
            return true;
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
        case GameSetting::FrameRateLimit:
            state.video.frame_rate_limit = value;
            return true;
        case GameSetting::ResolutionScale:
            state.video.resolution_scale = value;
            return true;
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

auto graphics_preset(GameSettingsState const& state) -> GameGraphicsPreset {
    auto const& video{state.video};
    auto const quality{video.view_distance_quality};
    if (!members_equal(quality, video)) {
        return GameGraphicsPreset::Custom;
    }

    return static_cast<GameGraphicsPreset>(static_cast<std::uint8_t>(quality) + 1);
}

auto set_game_setting_value(GameSettingsState& state, GameSetting id, GameGraphicsPreset value)
    -> bool {
    switch (id) {
        case GameSetting::OverallQuality:
            if (value != GameGraphicsPreset::Custom) {
                auto const quality{
                    static_cast<GameQualityLevel>(static_cast<std::uint8_t>(value) - 1)};
                assign_members(quality, state.video);
            }
            return true;
        default:
            return false;
    }
}

auto set_game_setting_value(GameSettingsState& state, GameSetting id, GameQualityLevel value)
    -> bool {
    switch (id) {
        case GameSetting::ViewDistanceQuality:
            state.video.view_distance_quality = value;
            return true;
        case GameSetting::AAQuality:
            state.video.aa_quality = value;
            return true;
        case GameSetting::ShadowQuality:
            state.video.shadow_quality = value;
            return true;
        case GameSetting::GlobalIlluminationQuality:
            state.video.global_illumination_quality = value;
            return true;
        case GameSetting::ReflectionsQuality:
            state.video.reflections_quality = value;
            return true;
        case GameSetting::PostProcessingQuality:
            state.video.post_processing_quality = value;
            return true;
        case GameSetting::TextureQuality:
            state.video.texture_quality = value;
            return true;
        case GameSetting::EffectsQuality:
            state.video.effects_quality = value;
            return true;
        case GameSetting::ShadingQuality:
            state.video.shading_quality = value;
            return true;
        default:
            return false;
    }
}

auto set_game_setting_value(GameSettingsState& state, GameSetting id, GameAntiAliasingMethod value)
    -> bool {
    switch (id) {
        case GameSetting::AAMethod:
            state.video.aa_method = value;
            return true;
        default:
            return false;
    }
}

} // namespace ioj
