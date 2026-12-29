#include <ioj/settings/player_settings_view.h>

#include <ioj/settings/game_settings.h>
#include <ioj/settings/setting_control_kind.h>

namespace ioj {
auto PlayerSettingsView::is_available(GameSettingsState const& draft, GameSetting setting) const
    -> bool {
    auto const& descriptor{game_setting_descriptor(setting)};
    return descriptor.control_kind != SettingControlKind::Custom &&
           game_setting_is_available(descriptor.availability_provider, draft);
}
}
