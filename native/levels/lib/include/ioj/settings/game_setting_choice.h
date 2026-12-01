#pragma once

#include <ioj/enum_strings.h>
#include <ioj/enum_traits.h>
#include <ioj/settings/game_anti_aliasing_method.h>
#include <ioj/settings/game_graphics_preset.h>
#include <ioj/settings/game_quality_level.h>
#include <ioj/settings/game_setting_option_provider.h>
#include <ioj/settings/game_window_mode.h>
#include <ioj/settings/screen_resolution.h>

#include <cassert>
#include <concepts>
#include <span>
#include <string>
#include <vector>

namespace ioj {
template <typename T>
struct GameSettingChoice {
    T value;
    std::string label;
};

auto resolution_choices(std::span<ScreenResolution const> resolutions)
    -> std::vector<GameSettingChoice<ScreenResolution>>;
auto frame_rate_choices() -> std::vector<GameSettingChoice<float>>;

template <typename T>
auto game_setting_choices(GameSettingOptionProvider provider,
                          std::span<ScreenResolution const> resolutions = {})
    -> std::vector<GameSettingChoice<T>> {
    using enum GameSettingOptionProvider;
    if (provider == None) {
        return {};
    }

    if constexpr (std::same_as<T, ScreenResolution>) {
        assert(provider == SupportedResolutions);
        return resolution_choices(resolutions);
    } else if constexpr (std::same_as<T, float>) {
        assert(provider == FrameRateLimits);
        return frame_rate_choices();
    } else {
        assert((std::same_as<T, GameWindowMode> && provider == WindowModes) ||
               (std::same_as<T, GameAntiAliasingMethod> && provider == AAMethods) ||
               (std::same_as<T, GameGraphicsPreset> && provider == GraphicsPresets) ||
               (std::same_as<T, GameQualityLevel> && provider == QualityLevels));
        std::vector<GameSettingChoice<T>> choices;
        for (auto const value : EnumTraits<T>::values) {
            choices.push_back({value, std::string{to_display_string(value)}});
        }
        return choices;
    }
}
}
