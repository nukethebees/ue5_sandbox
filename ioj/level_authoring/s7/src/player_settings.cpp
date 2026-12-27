#include <ioj/settings/player_settings.h>

#include <ioj/expected.h>
#include <ioj/levels/authoring/game_configuration.h>
#include <ioj/settings/game_setting.h>
#include <ioj/settings/game_setting_category.h>
#include <ioj/settings/game_settings.h>

#include <filesystem>
#include <utility>

namespace ioj {
auto PlayerSettings::load(s7::S7Sources& sources,
                          std::filesystem::path const& scripts,
                          std::filesystem::path user_settings_path) -> SettingsResult {
    auto app{levels::authoring::read_application_settings(sources, scripts)};
    if (!app) {
        return ioj::err<SettingsResult>(std::move(app.error()));
    }

    auto preferences{levels::authoring::read_user_settings(sources, scripts, user_settings_path)};
    if (!preferences) {
        return ioj::err<SettingsResult>(std::move(preferences.error()));
    }

    user_settings_path_ = std::move(user_settings_path);
    application_settings_ = *app;
    applied_settings_ = preferences->applied;
    saved_settings_ = preferences->applied;
    default_settings_ = preferences->defaults;
    return {};
}

void PlayerSettings::apply(AudioSettings const& values) {
    applied_settings_.audio = values;
}

void PlayerSettings::apply(ControlsSettings const& values) {
    applied_settings_.controls = values;
}

auto PlayerSettings::save_category(GameSettingCategory category,
                                   GameSettingsState const& state,
                                   GameSettingsState const& original_settings) -> SettingsResult {
    auto next{saved_settings_};
    for (auto const& descriptor : game_setting_descriptors()) {
        if (descriptor.category != category) {
            continue;
        }

        visit_game_setting(
            descriptor.id,
            [&](auto value, auto original) {
                if (value != original) {
                    set_game_setting_value(next, descriptor.id, value);
                }
            },
            state,
            original_settings);
    }

    if (category == GameSettingCategory::Controls &&
        state.controls.bindings != original_settings.controls.bindings) {
        next.controls.bindings = state.controls.bindings;
    }

    if (next == saved_settings_) {
        return {};
    }

    auto result{
        levels::authoring::save_user_settings(user_settings_path_, next, default_settings_)};
    if (result) {
        saved_settings_ = next;
    }

    return result;
}

}
