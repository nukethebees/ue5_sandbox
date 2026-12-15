#include <ioj/settings/game_anti_aliasing_method.h>
#include <ioj/settings/game_graphics_preset.h>
#include <ioj/settings/game_quality_level.h>
#include <ioj/settings/game_setting.h>
#include <ioj/settings/game_setting_availability_provider.h>
#include <ioj/settings/game_setting_category.h>
#include <ioj/settings/game_setting_device.h>
#include <ioj/settings/game_setting_option_provider.h>
#include <ioj/settings/game_settings.h>
#include <ioj/settings/game_settings_edit_state.h>
#include <ioj/settings/game_settings_state.h>
#include <ioj/settings/player_settings_view.h>
#include <ioj/settings/screen_resolution.h>

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <limits>
#include <utility>
#include <vector>

namespace ioj::tests {
TEST(GameSettings, TracksCategoryResetAndCancellation) {
    GameSettingsState applied;
    applied.audio.master_volume = 0.25f;
    auto defaults{applied};
    defaults.video.bit_options.set_vsync(true);
    defaults.audio.master_volume = 1.f;
    GameSettingsEditState state;
    state.begin(applied, defaults);
    EXPECT_FALSE(state.is_dirty());
    ASSERT_TRUE(state.set_setting(GameSetting::MasterVolume, 0.5f));
    EXPECT_TRUE(state.is_dirty(GameSettingCategory::Audio));
    EXPECT_FALSE(state.is_dirty(GameSettingCategory::Video));
    state.reset_category(GameSettingCategory::Video);
    EXPECT_TRUE(state.is_at_defaults(GameSettingCategory::Video));
    EXPECT_EQ(state.pending().audio.master_volume, 0.5f);
    EXPECT_TRUE(state.is_dirty(GameSettingCategory::Video));
    ASSERT_TRUE(state.set_setting(GameSetting::MotionBlur, true));
    state.cancel();
    EXPECT_FALSE(state.pending().video.bit_options.motion_blur());
    ASSERT_TRUE(state.set_setting(GameSetting::InvertGamepadPitch, true));
    EXPECT_TRUE(state.is_dirty(GameSettingCategory::Controls));
    state.reset_category(GameSettingCategory::Controls);
    EXPECT_FALSE(state.pending().controls.bit_options.invert_gamepad_pitch());
}

TEST(GameSettings, RunningDisplayPreservesPendingEdits) {
    GameSettingsState applied;
    applied.video.window_mode = GameWindowMode::Windowed;
    applied.video.resolution = {1280, 720};
    applied.audio.master_volume = 1.f;
    GameSettingsEditState state;
    state.begin(applied, applied);
    ASSERT_TRUE(state.set_setting(GameSetting::MasterVolume, 0.5f));

    ScreenResolution const desktop{1920, 1080};
    state.set_running_display({GameWindowMode::Borderless, desktop});
    EXPECT_FALSE(state.is_dirty(GameSettingCategory::Video));
    EXPECT_EQ(state.pending().video.window_mode, GameWindowMode::Borderless);
    EXPECT_EQ(state.pending().video.resolution, desktop);
    EXPECT_EQ(state.pending().audio.master_volume, 0.5f);

    state.cancel();
    EXPECT_EQ(state.pending().audio.master_volume, 1.f);
    EXPECT_EQ(state.pending().video.window_mode, GameWindowMode::Borderless);
    EXPECT_EQ(state.pending().video.resolution, desktop);
}

TEST(GameSettings, GraphicsPresetUpdatesOnlyQualityGroups) {
    GameSettingsState applied;
    applied.video.resolution_scale = 73.f;
    applied.video.bit_options.set_motion_blur(true);
    GameSettingsEditState state;
    state.begin(applied, applied);
    ASSERT_TRUE(state.set_setting(GameSetting::OverallQuality, GameGraphicsPreset::High));
    auto expected{applied};
    expected.video.overall_quality = GameGraphicsPreset::High;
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
    expected.video.overall_quality = GameGraphicsPreset::Custom;
    EXPECT_EQ(state.pending(), expected);
    ASSERT_TRUE(state.set_setting(GameSetting::OverallQuality, GameGraphicsPreset::Custom));
    EXPECT_EQ(state.pending(), expected);
}

TEST(GameSettings, NormalizesRangesAndChecksSuppliedCapabilities) {
    GameSettingsState state;
    EXPECT_FALSE(game_setting_is_available(GameSettingAvailabilityProvider::AAQuality, state));
    state.video.aa_method = GameAntiAliasingMethod::TAA;
    EXPECT_TRUE(game_setting_is_available(GameSettingAvailabilityProvider::AAQuality, state));
    auto const& volume{game_setting_descriptor(GameSetting::MasterVolume)};
    EXPECT_EQ(normalize_game_setting_value(volume, 4.f), 1.f);
    EXPECT_FALSE(normalize_game_setting_value(volume, true));
    EXPECT_FALSE(normalize_game_setting_value(volume, std::numeric_limits<float>::quiet_NaN()));
    EXPECT_FALSE(normalize_game_setting_value(game_setting_descriptor(GameSetting::AAQuality),
                                              static_cast<GameQualityLevel>(100)));
    std::array<ScreenResolution, 2> const supported{ScreenResolution{1920, 1080},
                                                    ScreenResolution{1280, 720}};
    PlayerSettingsView view{};
    view.launch_mode = LaunchDisplayMode::Windowed;
    GameSettingsEditState draft;
    state.video.window_mode = GameWindowMode::Windowed;
    draft.begin(state, state);
    EXPECT_TRUE(view.set_setting(draft, GameSetting::Resolution, supported.front(), supported));
    EXPECT_FALSE(
        view.set_setting(draft, GameSetting::Resolution, ScreenResolution{1, 1}, supported));
    std::array<ScreenResolution, 4> const resolutions{
        {{1920, 1080}, {1280, 720}, {1920, 1080}, {0, 0}}};
    auto const choices{game_setting_choices<ScreenResolution>(
        GameSettingOptionProvider::SupportedResolutions, resolutions)};
    ASSERT_EQ(choices.size(), 2);
    EXPECT_EQ(choices[0].value, (ScreenResolution{1280, 720}));
    EXPECT_EQ(choices[1].value, (ScreenResolution{1920, 1080}));
    EXPECT_EQ(game_setting_descriptor(GameSetting::MouseTurnSensitivity).device,
              GameSettingDevice::KeyboardMouse);
    EXPECT_EQ(game_setting_descriptor(GameSetting::GamepadTurnDeadZone).device,
              GameSettingDevice::Controller);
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
