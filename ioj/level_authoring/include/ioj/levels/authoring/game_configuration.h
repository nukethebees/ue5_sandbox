#pragma once

#include <ioj/file_manager.h>
#include <ioj/settings/application_settings.h>
#include <ioj/settings/game_settings_state.h>
#include <ioj/settings/screen_resolution.h>

#include <expected>
#include <string>
#include <string_view>

namespace ioj::s7 {
class S7Sources;
}

namespace ioj::levels::authoring {
struct UserSettings {
    GameSettingsState defaults;
    GameSettingsState applied;
};
using UserSettingsResult = std::expected<UserSettings, std::string>;
using ApplicationSettingsResult = std::expected<ApplicationSettings, std::string>;
using SavePreferencesResult = std::expected<void, std::string>;

auto read_application_settings(s7::S7Sources& sources, std::string_view script_root)
    -> ApplicationSettingsResult;
auto read_user_settings(s7::S7Sources& sources,
                        std::string_view script_root,
                        FileId personal_file,
                        ScreenResolution desktop) -> UserSettingsResult;
auto save_user_settings(FileManager& files,
                        FileId personal_file,
                        GameSettingsState const& state,
                        GameSettingsState const& defaults) -> SavePreferencesResult;
}
