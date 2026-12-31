#include <ioj/settings/player_settings.h>

#include <ioj/expected.h>
#include <ioj/levels/authoring/game_configuration.h>
#include <ioj/profiling/scope.h>
#include <ioj/settings/game_window_mode.h>
#include <ioj/settings/launch_display_mode.h>
#include <ioj/settings/screen_resolution.h>
#include <ioj/settings/window_display_settings.h>

#include <optional>
#include <string_view>
#include <utility>

namespace ioj {
auto PlayerSettings::load(s7::S7Sources& sources,
                          std::string_view scripts,
                          FileId user_settings_path,
                          ScreenResolution desktop,
                          std::optional<LaunchDisplayMode> requested_mode) -> SettingsResult {
    IOJ_PROFILE_SCOPE("PlayerSettings::load");
    auto app{levels::authoring::read_application_settings(sources, scripts)};
    if (!app) {
        return ioj::err<SettingsResult>(std::move(app.error()));
    }

    auto preferences{
        levels::authoring::read_user_settings(sources, scripts, user_settings_path, desktop)};
    if (!preferences) {
        return ioj::err<SettingsResult>(std::move(preferences.error()));
    }

    application_settings_ = *app;
    applied_settings_ = preferences->applied;
    saved_settings_ = preferences->applied;
    default_settings_ = preferences->defaults;
    launch_display_mode_ =
        requested_mode.value_or(saved_settings_.video.window_mode == GameWindowMode::Windowed
                                    ? LaunchDisplayMode::Windowed
                                    : LaunchDisplayMode::Borderless);
    return {};
}

auto PlayerSettings::saved_display() const noexcept -> WindowDisplaySettings {
    return {saved_settings_.video.window_mode, saved_settings_.video.resolution};
}

void PlayerSettings::set_running_display(WindowDisplaySettings display) noexcept {
    applied_settings_.video.window_mode = display.mode;
    applied_settings_.video.resolution = display.resolution;
}

auto PlayerSettings::save_and_apply(FileManager& files,
                                    FileId user_settings_path,
                                    GameSettingsState const& pending) -> SettingsResult {
    auto next{pending};
    if (pending.video.window_mode == applied_settings_.video.window_mode) {
        next.video.window_mode = saved_settings_.video.window_mode;
    }
    if (pending.video.resolution == applied_settings_.video.resolution) {
        next.video.resolution = saved_settings_.video.resolution;
    }

    if (next != saved_settings_) {
        auto result{levels::authoring::save_user_settings(
            files, user_settings_path, next, default_settings_)};
        if (!result) {
            return result;
        }
        saved_settings_ = next;
    }

    applied_settings_ = pending;
    return {};
}

}
