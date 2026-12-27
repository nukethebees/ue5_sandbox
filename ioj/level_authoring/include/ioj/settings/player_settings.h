#pragma once

#include <ioj/settings/application_settings.h>
#include <ioj/settings/audio_settings.h>
#include <ioj/settings/controls_settings.h>
#include <ioj/settings/game_setting_category.h>
#include <ioj/settings/game_settings_state.h>
#include <ioj/settings/settings_result.h>

#include <filesystem>

namespace ioj::s7 {
class S7Sources;
}

namespace ioj {
class PlayerSettings {
  public:
    auto load(s7::S7Sources& sources,
              std::filesystem::path const& scripts,
              std::filesystem::path user_settings_path) -> SettingsResult;

    auto application() const -> ApplicationSettings const& { return application_settings_; }
    auto applied() const -> GameSettingsState const& { return applied_settings_; }
    auto defaults() const -> GameSettingsState const& { return default_settings_; }
    void apply(AudioSettings const& values);
    void apply(ControlsSettings const& values);
    auto save_category(GameSettingCategory category,
                       GameSettingsState const& state,
                       GameSettingsState const& original_settings) -> SettingsResult;

  private:
    std::filesystem::path user_settings_path_;

    ApplicationSettings application_settings_{};
    GameSettingsState saved_settings_{};
    GameSettingsState default_settings_{};
    GameSettingsState applied_settings_{};
};
}
