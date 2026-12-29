#include "app/application_command.h"
#include "app/application_command_manager.h"
#include "app/application_error.h"
#include "app/application_errors.h"
#include "app/launch_request.h"
#include <ioj/input/logical/actions.h>
#include <ioj/levels/launch_options.h>
#include <ioj/menu/main_menu.h>
#include <ioj/menu/menu_destination.h>
#include <ioj/settings/game_setting.h>
#include <ioj/settings/player_settings.h>

#include <gtest/gtest.h>

#include <string>

namespace ioj::tests {

TEST(ApplicationErrors, FatalChecksPreserveDiagnosticHistory) {
    ApplicationErrors errors;
    testing::internal::CaptureStderr();
    EXPECT_FALSE(errors.has_fatal());

    auto const warning{errors.warn(ApplicationErrorKind::LoadLevel, "Missing level")};
    EXPECT_FALSE(errors.has_fatal());
    EXPECT_FALSE(errors.has_fatal());

    auto const fatal{errors.fatal(ApplicationErrorKind::LoadLevel, "Missing level")};
    EXPECT_NE(warning, fatal);
    EXPECT_TRUE(errors.has_fatal());
    EXPECT_TRUE(errors.has_fatal());

    auto const latest{errors.warn(ApplicationErrorKind::SaveProfile, "Profile not saved")};
    EXPECT_TRUE(errors.has_fatal());
    EXPECT_TRUE(testing::internal::GetCapturedStderr().empty());

    for (int i = 0; i < 2; ++i) {
        testing::internal::CaptureStderr();
        errors.report();
        auto output{testing::internal::GetCapturedStderr()};
        std::erase(output, '\r');
        EXPECT_EQ(output, "Missing level\n[LoadLevel] Missing level\nProfile not saved\n");
        EXPECT_TRUE(errors.has_fatal());
    }

    EXPECT_EQ(errors.message(warning), "Missing level");
    EXPECT_EQ(errors.message(fatal), "Missing level");
    EXPECT_EQ(errors.message(latest), "Profile not saved");
}

TEST(ApplicationCommandManager, ResolvesLeavePromptOnceAndNavigatesOnlyAfterDiscard) {
    ApplicationCommandManager commands;
    PlayerSettings const settings{};
    MainMenu menu;
    menu.select_page(MainMenuItem::Audio);
    ASSERT_TRUE(menu.settings_draft().set_setting(GameSetting::MasterVolume, 0.4f));
    auto const destination{MenuDestination::make_page(MainMenuItem::Controls)};

    for (auto result : {SettingsPromptResult::Stay, SettingsPromptResult::Discard}) {
        ASSERT_TRUE(menu.confirm_navigation(destination));
        commands.close_settings_prompt(menu, result);
        EXPECT_EQ(menu.transaction(), SettingsTransaction::Closing);
        EXPECT_FALSE(menu.activate(MenuControl::Discard, {}));
        EXPECT_FALSE(menu.navigate(MenuCommand::Back, {}));

        auto const dispatched{commands.dispatch(
            DispatchContext::Menu, menu, settings, nullptr, nullptr, false, nullptr)};
        EXPECT_EQ(dispatched, DispatchResult::Continue);
        EXPECT_EQ(menu.transaction(), SettingsTransaction::Editing);
        bool const leaving{result == SettingsPromptResult::Discard};
        EXPECT_EQ(menu.page(), leaving ? MainMenuItem::Controls : MainMenuItem::Audio);
        EXPECT_EQ(menu.settings_draft().is_dirty(), !leaving);
        EXPECT_TRUE(commands.empty());
    }
}

TEST(ApplicationCommandManager, SaveAfterFailureHasNoLeaveDestination) {
    PlayerSettings const settings{};

    MainMenu menu;
    menu.select_page(MainMenuItem::Video);
    ASSERT_TRUE(menu.settings_draft().set_setting(
        GameSetting::VSync, !menu.settings_draft().value<bool>(GameSetting::VSync)));
    ASSERT_TRUE(menu.confirm_navigation(MenuDestination::make_page(MainMenuItem::Audio)));
    menu.set_transaction(SettingsTransaction::Saving);
    menu.set_transaction(SettingsTransaction::Editing);

    ApplicationCommandManager commands;
    menu.set_transaction(SettingsTransaction::Saving);
    commands.close_settings_prompt(menu, SettingsPromptResult::Saved);

    auto const dispatched{
        commands.dispatch(DispatchContext::Menu, menu, settings, nullptr, nullptr, false, nullptr)};
    EXPECT_EQ(dispatched, DispatchResult::Continue);
    EXPECT_EQ(menu.transaction(), SettingsTransaction::Editing);
    EXPECT_EQ(menu.page(), MainMenuItem::Video);
    EXPECT_TRUE(commands.empty());
}

TEST(ApplicationCommandManager, PreservesLaunchOrderAndPayloadsAcrossChildBoundaries) {
    ApplicationCommandManager commands;
    PlayerSettings const settings{};
    MainMenu menu;
    LaunchRequest const first{LevelHandle{3, 1}, {levels::launch::TimeScale{0.5}}};
    LaunchRequest const second{LevelHandle{7, 2}, {levels::launch::TimeScale{2.0}}};
    commands.navigate(MenuDestination::make_page(MainMenuItem::Audio));
    commands.synchronize_resize();
    commands.launch(first);
    commands.toggle_fullscreen();
    commands.launch(second);

    LaunchRequest request;
    auto const check_launch = [&](DispatchResult window, LaunchRequest const& expected) {
        auto const operation{commands.dispatch(
            DispatchContext::Menu, menu, settings, nullptr, nullptr, false, nullptr)};
        ASSERT_EQ(operation, window);
        EXPECT_EQ(menu.page(), MainMenuItem::Audio);

        auto const child{commands.dispatch(
            DispatchContext::Menu, menu, settings, nullptr, nullptr, false, nullptr)};
        ASSERT_EQ(child, DispatchResult::Leave);
        ASSERT_FALSE(commands.empty());

        auto const outside{commands.dispatch(
            DispatchContext::Outside, menu, settings, nullptr, nullptr, false, &request)};
        ASSERT_EQ(outside, DispatchResult::Launch);
        EXPECT_EQ(request.level_handle, expected.level_handle);
        EXPECT_EQ(request.options.requested_time_scale, expected.options.requested_time_scale);
    };
    check_launch(DispatchResult::SynchronizeResize, first);
    check_launch(DispatchResult::ToggleFullscreen, second);

    EXPECT_TRUE(commands.empty());
    auto const drained{commands.dispatch(
        DispatchContext::Outside, menu, settings, nullptr, nullptr, false, &request)};
    EXPECT_EQ(drained, DispatchResult::Continue);
}

}
