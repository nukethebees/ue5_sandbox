#pragma once

#include <cstdint>

namespace ioj {
enum class GameSetting : std::uint8_t {
    Resolution,
    WindowMode,
    VSync,
    FrameRateLimit,
    ResolutionScale,
    OverallQuality,
    ViewDistanceQuality,
    AAMethod,
    AAQuality,
    ShadowQuality,
    GlobalIlluminationQuality,
    ReflectionsQuality,
    PostProcessingQuality,
    TextureQuality,
    EffectsQuality,
    ShadingQuality,
    Bloom,
    MotionBlur,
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
