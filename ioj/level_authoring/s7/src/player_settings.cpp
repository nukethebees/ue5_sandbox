#include <ioj/settings/player_settings.h>

#include <ioj/levels/authoring/game_configuration.h>
#include <ioj/profiling/scope.h>
#include <ioj/settings/game_window_mode.h>
#include <ioj/settings/launch_display_mode.h>
#include <ioj/settings/screen_resolution.h>
#include <ioj/settings/window_display_settings.h>

#include <optional>
#include <string_view>

namespace ioj {
auto PlayerSettings::load(s7::S7Sources& sources,
                          std::string_view scripts,
                          FileId user_settings_path,
                          ScreenResolution desktop,
                          std::optional<LaunchDisplayMode> requested_mode) -> void {
    IOJ_PROFILE_SCOPE("PlayerSettings::load");
    application_settings_ = levels::authoring::read_application_settings(sources, scripts);
    applied_settings_ =
        levels::authoring::read_user_settings(sources, scripts, user_settings_path, desktop);
    launch_display_mode_ =
        requested_mode.value_or(applied_settings_.video.window_mode == GameWindowMode::Windowed
                                    ? LaunchDisplayMode::Windowed
                                    : LaunchDisplayMode::Borderless);
}

auto PlayerSettings::display() const noexcept -> WindowDisplaySettings {
    return {applied_settings_.video.window_mode, applied_settings_.video.resolution};
}

void PlayerSettings::set_running_display(WindowDisplaySettings display) noexcept {
    applied_settings_.video.window_mode = display.mode;
    applied_settings_.video.resolution = display.resolution;
}
}
