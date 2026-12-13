#pragma once

#include <ioj/settings/application_settings.h>
#include <ioj/settings/game_setting_choice.h>
#include <ioj/settings/game_setting_option_provider.h>
#include <ioj/settings/game_setting_value_type.h>
#include <ioj/settings/game_settings.h>
#include <ioj/settings/game_settings_edit_state.h>
#include <ioj/settings/launch_display_mode.h>

#include <algorithm>
#include <cassert>
#include <concepts>
#include <format>
#include <span>
#include <type_traits>
#include <utility>
#include <vector>

namespace ioj {
struct PlayerSettingsView {
    auto is_available(GameSettingsState const& draft, GameSetting setting) const -> bool;
    template <typename T>
    auto choices(GameSettingsState const& draft,
                 GameSettingOptionProvider provider,
                 std::span<ScreenResolution const> resolutions) const
        -> std::vector<GameSettingChoice<T>> {
        auto result{game_setting_choices<T>(provider, resolutions)};
        if constexpr (std::same_as<T, ScreenResolution>) {
            if (provider == GameSettingOptionProvider::SupportedResolutions &&
                !std::ranges::contains(resolutions, draft.video.resolution)) {
                auto const size{draft.video.resolution};
                result.push_back({size, std::format("{} x {}", size.width, size.height)});
            }
        } else if constexpr (std::same_as<T, GameWindowMode>) {
            std::erase_if(result, [](auto const& choice) {
                return choice.value == GameWindowMode::Fullscreen;
            });
        }
        return result;
    }

    void visit_choices(GameSettingsState const& draft,
                       GameSetting setting,
                       std::span<ScreenResolution const> resolutions,
                       auto operation) const {
        auto const provider{game_setting_descriptor(setting).options_provider};
        visit_game_setting(
            setting,
            [&]<typename T>(T current) {
                if constexpr (std::same_as<T, bool>) {
                    assert(false && "Boolean settings use toggle controls");
                    std::unreachable();
                } else {
                    operation(current, choices<T>(draft, provider, resolutions));
                }
            },
            draft);
    }

    template <typename T>
    auto set_setting(GameSettingsEditState& edit,
                     GameSetting setting,
                     T value,
                     std::span<ScreenResolution const> resolutions) const -> bool {
        auto const& draft{edit.pending()};
        auto const& descriptor{game_setting_descriptor(setting)};
        if (!is_available(draft, setting) ||
            descriptor.value_type != game_setting_value_type(std::type_identity<T>{})) {
            return false;
        }

        if constexpr (!std::same_as<T, bool>) {
            if (descriptor.control_kind == SettingControlKind::Choice) {
                auto const allowed{choices<T>(draft, descriptor.options_provider, resolutions)};
                if (!std::ranges::contains(allowed, value, &GameSettingChoice<T>::value)) {
                    return false;
                }
            }
        }

        auto const previous{draft.video.window_mode};
        if (!edit.set_setting(setting, value)) {
            return false;
        }

        if (setting == GameSetting::WindowMode && draft.video.window_mode != previous) {
            auto const mode{draft.video.window_mode};
            auto const restore_size{mode == GameWindowMode::Windowed &&
                                    applied_values.video.window_mode != mode};
            edit.set_setting(GameSetting::Resolution,
                             restore_size ? saved_resolution : applied_values.video.resolution);
        }
        return true;
    }

    ApplicationSettings application;
    GameSettingsState applied_values;
    GameSettingsState defaults;
    LaunchDisplayMode launch_mode;
    ScreenResolution saved_resolution;
};
}
