#pragma once

#include <ioj/settings/application_settings.h>
#include <ioj/settings/game_setting_choice.h>
#include <ioj/settings/game_settings.h>
#include <ioj/settings/game_settings_edit_state.h>
#include <ioj/settings/game_window_mode.h>
#include <ioj/settings/screen_resolution.h>

#include <cassert>
#include <concepts>
#include <utility>

namespace ioj {
struct PlayerSettingsView {
    auto is_available(GameSettingsState const& draft, GameSetting setting) const -> bool;

    void visit_choices(GameSettingsState const& draft, GameSetting setting, auto operation) const {
        auto const provider{game_setting_descriptor(setting).options_provider};
        visit_game_setting(
            setting,
            [&]<typename T>(T current) {
                if constexpr (std::same_as<T, bool> || std::same_as<T, ScreenResolution> ||
                              std::same_as<T, GameWindowMode>) {
                    assert(false && "Setting does not use a choice control");
                    std::unreachable();
                } else {
                    operation(current, game_setting_choices<T>(provider));
                }
            },
            draft);
    }

    template <typename T>
    auto set_setting(GameSettingsEditState& edit, GameSetting setting, T value) const -> bool {
        return is_available(edit.pending(), setting) && edit.set_setting(setting, value);
    }

    ApplicationSettings application;
    GameSettingsState applied_values;
    GameSettingsState defaults;
};
}
