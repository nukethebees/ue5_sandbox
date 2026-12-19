#pragma once

#include <cstdint>

namespace ioj {
enum class GameSettingOptionProvider : std::uint8_t {
    None,
    AAMethods,
    FrameRateLimits,
    GraphicsPresets,
    QualityLevels,
    SupportedResolutions,
    WindowModes,
};
} // namespace ioj
