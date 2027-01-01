#pragma once

#include <ioj/file_manager.h>
#include <ioj/settings/application_settings.h>
#include <ioj/settings/game_settings_state.h>
#include <ioj/settings/launch_display_mode.h>
#include <ioj/settings/screen_resolution.h>
#include <ioj/settings/window_display_settings.h>

#include <optional>
#include <string_view>

namespace ioj::s7 {
class S7Sources;
}

namespace ioj {
class PlayerSettings {
  public:
    auto load(s7::S7Sources& sources,
              std::string_view scripts,
              FileId user_settings_path,
              ScreenResolution desktop,
              std::optional<LaunchDisplayMode> requested_mode) -> void;

    auto application() const noexcept -> ApplicationSettings const& {
        return application_settings_;
    }
    auto applied() const noexcept -> GameSettingsState const& { return applied_settings_; }
    auto launch_display_mode() const noexcept -> LaunchDisplayMode { return launch_display_mode_; }
    void set_running_display(WindowDisplaySettings display) noexcept;
    auto display() const noexcept -> WindowDisplaySettings;

  private:
    LaunchDisplayMode launch_display_mode_{};

    ApplicationSettings application_settings_{};
    GameSettingsState applied_settings_{};
};
}
