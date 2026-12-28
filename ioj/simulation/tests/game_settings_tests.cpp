#include <ioj/settings/game_setting.h>
#include <ioj/settings/game_setting_category.h>
#include <ioj/settings/game_settings.h>
#include <ioj/settings/game_settings_edit_state.h>
#include <ioj/settings/game_settings_state.h>

#include <gtest/gtest.h>

#include <limits>
#include <vector>

namespace ioj::tests {
TEST(GameSettings, TracksCategoryResetAndCancellation) {
    GameSettingsState applied;
    applied.audio.master_volume = 0.25f;
    auto defaults{applied};
    defaults.audio.master_volume = 1.f;
    GameSettingsEditState state;
    state.begin(applied, defaults);
    EXPECT_FALSE(state.is_dirty());
    ASSERT_TRUE(state.set_setting(GameSetting::MasterVolume, 0.5f));
    EXPECT_TRUE(state.is_dirty(GameSettingCategory::Audio));
    ASSERT_TRUE(state.set_setting(GameSetting::InvertGamepadPitch, true));
    EXPECT_TRUE(state.is_dirty(GameSettingCategory::Controls));
    state.reset_category(GameSettingCategory::Controls);
    EXPECT_TRUE(state.is_at_defaults(GameSettingCategory::Controls));
    EXPECT_EQ(state.pending().audio.master_volume, 0.5f);
    state.cancel();
    EXPECT_EQ(state.pending(), applied);
}

TEST(GameSettings, NormalizesVolumeAndRejectsInvalidValues) {
    auto const& volume{game_setting_descriptor(GameSetting::MasterVolume)};
    EXPECT_EQ(normalize_game_setting_value(volume, 4.f), 1.f);
    EXPECT_FALSE(normalize_game_setting_value(volume, true));
    EXPECT_FALSE(normalize_game_setting_value(volume, std::numeric_limits<float>::quiet_NaN()));
}

TEST(GameSettings, BindingConflictsReplaceOnlyTheOtherMapping) {
    GameSettingsEditState draft;
    using enum FlightMapping;
    GameSettingsState applied{};
    applied.controls.bindings[FlightFirePrimaryKeyboardMouse] = PhysicalKey::LeftMouseButton;
    draft.begin(applied, applied);
    auto const key{draft.pending().controls.bindings[FlightFirePrimaryKeyboardMouse]};
    EXPECT_FALSE(draft.set_binding(FlightBoostKeyboardMouse, key, false));
    EXPECT_EQ(draft.binding_conflicts(FlightBoostKeyboardMouse, key),
              (std::vector{FlightFirePrimaryKeyboardMouse}));
    draft.manage_binding(FlightBoostKeyboardMouse);
    draft.navigate_binding(MenuCommand::Accept);
    ASSERT_EQ(draft.binding_edit().prompt, BindingPrompt::Capture);
    draft.capture_binding(PhysicalKey::GamepadFaceButtonBottom);
    EXPECT_EQ(draft.binding_edit().prompt, BindingPrompt::Unsupported);
    draft.capture_binding(key);
    ASSERT_EQ(draft.binding_edit().prompt, BindingPrompt::Conflict);
    EXPECT_EQ(draft.pending().controls.bindings[FlightFirePrimaryKeyboardMouse], key);
    draft.navigate_binding(MenuCommand::Accept);
    EXPECT_EQ(draft.binding_edit().prompt, BindingPrompt::Closed);
    EXPECT_EQ(draft.pending().controls.bindings[FlightFirePrimaryKeyboardMouse],
              PhysicalKey::Unbound);
    EXPECT_EQ(draft.pending().controls.bindings[FlightBoostKeyboardMouse], key);
    EXPECT_TRUE(draft.is_dirty(GameSettingCategory::Controls));
    draft.cancel();
    EXPECT_FALSE(draft.is_dirty());
}
}
