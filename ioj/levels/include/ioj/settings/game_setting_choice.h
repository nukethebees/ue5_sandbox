#pragma once

#include <ioj/enum_strings.h>
#include <ioj/enum_traits.h>
#include <ioj/settings/game_anti_aliasing_method.h>
#include <ioj/settings/game_graphics_preset.h>
#include <ioj/settings/game_quality_level.h>
#include <ioj/settings/game_setting_option_provider.h>

#include <array>
#include <cassert>
#include <concepts>
#include <cstddef>
#include <span>
#include <string_view>

namespace ioj {
template <typename T>
struct GameSettingChoice {
    T value;
    std::string_view label;
};

template <typename T>
auto game_setting_choices(GameSettingOptionProvider provider) noexcept
    -> std::span<GameSettingChoice<T> const> {
    using enum GameSettingOptionProvider;
    if (provider == None) {
        return {};
    }

    if constexpr (std::same_as<T, float>) {
        assert(provider == FrameRateLimits);
        static constexpr GameSettingChoice<float> limits[]{
            {0.f, "Uncapped"},
            {30.f, "30"},
            {60.f, "60"},
            {90.f, "90"},
            {120.f, "120"},
            {144.f, "144"},
            {165.f, "165"},
            {240.f, "240"},
        };
        return limits;
    } else {
        assert((std::same_as<T, GameAntiAliasingMethod> && provider == AAMethods) ||
               (std::same_as<T, GameGraphicsPreset> && provider == GraphicsPresets) ||
               (std::same_as<T, GameQualityLevel> && provider == QualityLevels));
        static constexpr auto choices = [] {
            std::array<GameSettingChoice<T>, EnumTraits<T>::values.size()> result{};
            std::size_t index{};
            for (auto const value : EnumTraits<T>::values) {
                result[index++] = {value, to_display_string(value)};
            }
            return result;
        }();
        return choices;
    }
}
}
