#pragma once

#include <ioj/file_manager.h>
#include <ioj/settings/application_settings.h>
#include <ioj/settings/game_settings_state.h>
#include <ioj/settings/screen_resolution.h>

#include <string_view>

namespace ioj::s7 {
class S7Sources;
}

namespace ioj::levels::authoring {
auto read_application_settings(s7::S7Sources& sources, std::string_view script_root)
    -> ApplicationSettings;
auto read_user_settings(s7::S7Sources& sources,
                        std::string_view script_root,
                        FileId personal_file,
                        ScreenResolution desktop) -> GameSettingsState;
}
