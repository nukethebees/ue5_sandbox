#include <ioj/settings/player_settings_view.h>

#include <ioj/settings/game_settings.h>

namespace ioj {
auto PlayerSettingsView::is_available(GameSettingsState const& draft, GameSetting setting) const
    -> bool {
    auto const display_editable{launch_mode != LaunchDisplayMode::Headless};
    switch (setting) {
        case GameSetting::WindowMode:
            return display_editable;
        case GameSetting::Resolution:
            return display_editable && draft.video.window_mode == GameWindowMode::Windowed;
        default:
            break;
    }

    return game_setting_is_available(game_setting_descriptor(setting).availability_provider, draft);
}
}
