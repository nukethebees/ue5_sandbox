#include <ioj/settings/game_anti_aliasing_method.h>
#include <ioj/settings/game_graphics_preset.h>
#include <ioj/settings/game_quality_level.h>
#include <ioj/settings/game_setting.h>
#include <ioj/settings/game_setting_availability_provider.h>
#include <ioj/settings/game_setting_category.h>
#include <ioj/settings/game_settings.h>
#include <ioj/settings/game_settings_edit_state.h>
#include <ioj/settings/game_settings_state.h>
#include <ioj/settings/game_window_mode.h>
#include <ioj/settings/player_settings_view.h>
#include <ioj/settings/screen_resolution.h>

#include <gtest/gtest.h>

#include <limits>

namespace ioj::tests {
TEST(GameSettings, ResetOnlyChangesTheSelectedCategory) {
    GameSettingsState applied;
    auto defaults{applied};
    defaults.video.vsync = true;
    defaults.audio.master_volume = 1.f;
    GameSettingsEditState state;
    state.initialize(applied, defaults);

    ASSERT_TRUE(state.set_setting(GameSetting::MasterVolume, 0.5f));
    state.reset_category(GameSettingCategory::Video);
    EXPECT_TRUE(state.is_at_defaults(GameSettingCategory::Video));
    EXPECT_EQ(state.pending().audio.master_volume, 0.5f);
    EXPECT_TRUE(state.pending().video.vsync);

    ASSERT_TRUE(state.set_setting(GameSetting::InvertGamepadPitch, true));
    EXPECT_TRUE(state.pending().controls.invert_gamepad_pitch);
    state.reset_category(GameSettingCategory::Controls);
    EXPECT_FALSE(state.pending().controls.invert_gamepad_pitch);
}

TEST(GameSettings, RunningDisplayPreservesPendingEdits) {
    GameSettingsState applied;
    applied.video.window_mode = GameWindowMode::Windowed;
    applied.video.resolution = {1280, 720};
    applied.audio.master_volume = 1.f;
    GameSettingsEditState state;
    state.initialize(applied, applied);
    ASSERT_TRUE(state.set_setting(GameSetting::MasterVolume, 0.5f));

    ScreenResolution const desktop{1920, 1080};
    state.set_running_display({applied.video.window_mode, applied.video.resolution},
                              {GameWindowMode::Borderless, desktop});
    ASSERT_TRUE(state.set_setting(GameSetting::VSync, !applied.video.vsync));
    state.reset_category(GameSettingCategory::Video);
    EXPECT_TRUE(state.is_at_defaults(GameSettingCategory::Video));
    EXPECT_EQ(state.pending().video.window_mode, GameWindowMode::Borderless);
    EXPECT_EQ(state.pending().video.resolution, desktop);
    EXPECT_EQ(state.pending().audio.master_volume, 0.5f);

    ScreenResolution const resized{1600, 900};
    state.set_running_display({GameWindowMode::Windowed, desktop},
                              {GameWindowMode::Fullscreen, resized});
    EXPECT_EQ(state.pending().video.window_mode, GameWindowMode::Borderless);
    EXPECT_EQ(state.pending().video.resolution, resized);

    state.set_running_display({GameWindowMode::Borderless, desktop},
                              {GameWindowMode::Windowed, applied.video.resolution});
    EXPECT_EQ(state.pending().video.window_mode, GameWindowMode::Windowed);
    EXPECT_EQ(state.pending().video.resolution, resized);
    EXPECT_EQ(state.pending().audio.master_volume, 0.5f);
}

TEST(GameSettings, GraphicsPresetUpdatesOnlyQualityGroups) {
    GameSettingsState applied;
    applied.video.resolution_scale = 73.f;
    applied.video.motion_blur = true;
    GameSettingsEditState state;
    state.initialize(applied, applied);
    ASSERT_TRUE(state.set_setting(GameSetting::OverallQuality, GameGraphicsPreset::High));
    auto expected{applied};
    EXPECT_EQ(state.value<GameGraphicsPreset>(GameSetting::OverallQuality),
              GameGraphicsPreset::High);
    expected.video.view_distance_quality = GameQualityLevel::High;
    expected.video.aa_quality = GameQualityLevel::High;
    expected.video.shadow_quality = GameQualityLevel::High;
    expected.video.global_illumination_quality = GameQualityLevel::High;
    expected.video.reflections_quality = GameQualityLevel::High;
    expected.video.post_processing_quality = GameQualityLevel::High;
    expected.video.texture_quality = GameQualityLevel::High;
    expected.video.effects_quality = GameQualityLevel::High;
    expected.video.shading_quality = GameQualityLevel::High;
    EXPECT_EQ(state.pending(), expected);
    ASSERT_TRUE(state.set_setting(GameSetting::ShadowQuality, GameQualityLevel::Medium));
    expected.video.shadow_quality = GameQualityLevel::Medium;
    EXPECT_EQ(state.value<GameGraphicsPreset>(GameSetting::OverallQuality),
              GameGraphicsPreset::Custom);
    EXPECT_EQ(state.pending(), expected);
    ASSERT_TRUE(state.set_setting(GameSetting::OverallQuality, GameGraphicsPreset::Custom));
    EXPECT_EQ(state.pending(), expected);
}

TEST(GameSettings, NormalizesRangesAndChecksAvailability) {
    GameSettingsState state;
    EXPECT_FALSE(game_setting_is_available(GameSettingAvailabilityProvider::AAQuality, state));
    state.video.aa_method = GameAntiAliasingMethod::Taa;
    EXPECT_TRUE(game_setting_is_available(GameSettingAvailabilityProvider::AAQuality, state));
    auto const& volume{game_setting_descriptor(GameSetting::MasterVolume)};
    EXPECT_EQ(normalize_game_setting_value(volume, 4.f), 1.f);
    EXPECT_FALSE(normalize_game_setting_value(volume, true));
    EXPECT_FALSE(normalize_game_setting_value(volume, std::numeric_limits<float>::quiet_NaN()));

    PlayerSettingsView const view{};
    state.video.window_mode = GameWindowMode::Windowed;
    EXPECT_FALSE(view.is_available(state, GameSetting::Resolution));
    EXPECT_FALSE(view.is_available(state, GameSetting::WindowMode));
    EXPECT_TRUE(view.is_available(state, GameSetting::VSync));
}

TEST(GameSettings, BindingConflictsReplaceOnlyTheOtherMapping) {
    GameSettingsEditState draft;
    using enum FlightMapping;
    GameSettingsState applied{};
    applied.controls.bindings[FlightFirePrimaryKeyboardMouse] = PhysicalKey::LeftMouseButton;
    draft.initialize(applied, applied);
    auto const key{draft.pending().controls.bindings[FlightFirePrimaryKeyboardMouse]};
    EXPECT_FALSE(draft.set_binding(FlightBoostKeyboardMouse, key, false));
    auto const conflicts{draft.binding_conflicts(FlightBoostKeyboardMouse, key)};
    ASSERT_EQ(conflicts.count, 1U);
    EXPECT_EQ(conflicts.mappings[0], FlightFirePrimaryKeyboardMouse);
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
}
}
