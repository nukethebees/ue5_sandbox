#include "app/application_command.h"
#include "app/application_command_manager.h"
#include "app/application_errors.h"
#include "app/launch_request.h"
#include "app/run_mode.h"
#include <ioj/input/logical/actions.h>
#include <ioj/levels/launch_options.h>
#include <ioj/menu/main_menu.h>
#include <ioj/menu/menu_destination.h>
#include <ioj/settings/game_setting.h>
#include <ioj/settings/player_settings.h>

#include <gtest/gtest.h>

namespace ioj::tests {

TEST(ApplicationCommandManager, ResolvesLeavePromptOnceAndNavigatesOnlyAfterDiscard) {
    ApplicationCommandManager commands;
    ApplicationErrors errors;
    PlayerSettings const settings{};
    MainMenu menu;
    menu.select_page(MainMenuItem::Audio);
    ASSERT_TRUE(menu.settings_draft().set_setting(GameSetting::MasterVolume, 0.4f));
    auto const destination{MenuDestination::make_page(MainMenuItem::Controls)};

    for (auto result : {SettingsPromptResult::Stay, SettingsPromptResult::Discard}) {
        ASSERT_TRUE(menu.confirm_navigation(destination));
        commands.close_settings_prompt(menu, result);
        EXPECT_EQ(menu.transaction(), SettingsTransaction::Closing);
        EXPECT_FALSE(menu.activate(MenuControl::Discard, {}, {}));
        EXPECT_FALSE(menu.navigate(MenuCommand::Back, {}, {}));

        auto const dispatched{commands.dispatch_menu(menu, settings, errors, RunMode::Play)};
        ASSERT_TRUE(dispatched);
        EXPECT_EQ(*dispatched, DispatchResult::Continue);
        EXPECT_EQ(menu.transaction(), SettingsTransaction::Editing);
        bool const leaving{result == SettingsPromptResult::Discard};
        EXPECT_EQ(menu.page(), leaving ? MainMenuItem::Controls : MainMenuItem::Audio);
        EXPECT_EQ(menu.settings_draft().is_dirty(), !leaving);
        EXPECT_TRUE(commands.empty());
    }
}

TEST(ApplicationCommandManager, SaveAfterFailureOrDisplayRevertHasNoLeaveDestination) {
    PlayerSettings const settings{};
    ApplicationErrors errors;

    for (auto interrupted : {SettingsTransaction::Saving, SettingsTransaction::ConfirmDisplay}) {
        MainMenu menu;
        menu.select_page(MainMenuItem::Video);
        ASSERT_TRUE(menu.settings_draft().set_setting(
            GameSetting::VSync, !menu.settings_draft().value<bool>(GameSetting::VSync)));
        ASSERT_TRUE(menu.confirm_navigation(MenuDestination::make_page(MainMenuItem::Audio)));
        menu.set_transaction(interrupted);
        menu.set_transaction(SettingsTransaction::Editing);

        ApplicationCommandManager commands;
        menu.set_transaction(SettingsTransaction::Saving);
        commands.close_settings_prompt(menu, SettingsPromptResult::Saved);

        auto const dispatched{commands.dispatch_menu(menu, settings, errors, RunMode::Play)};
        ASSERT_TRUE(dispatched);
        EXPECT_EQ(*dispatched, DispatchResult::Continue);
        EXPECT_EQ(menu.transaction(), SettingsTransaction::Editing);
        EXPECT_EQ(menu.page(), MainMenuItem::Video);
        EXPECT_TRUE(commands.empty());
    }
}

TEST(ApplicationCommandManager, PreservesLaunchOrderAndPayloadsAcrossChildBoundaries) {
    ApplicationCommandManager commands;
    ApplicationErrors errors;
    PlayerSettings const settings{};
    MainMenu menu;
    LaunchRequest const first{LevelHandle{3, 1}, {levels::launch::TimeScale{0.5}}, true};
    LaunchRequest const second{LevelHandle{7, 2}, {levels::launch::TimeScale{2.0}}, false};
    commands.navigate(MenuDestination::make_page(MainMenuItem::Audio));
    commands.launch(first);
    commands.launch(second);

    LaunchRequest request;
    for (auto const& expected : {first, second}) {
        auto const child{commands.dispatch_menu(menu, settings, errors, RunMode::Play)};
        ASSERT_TRUE(child);
        ASSERT_EQ(*child, DispatchResult::Leave);
        EXPECT_EQ(menu.page(), MainMenuItem::Audio);
        ASSERT_FALSE(commands.empty());

        auto const outside{
            commands.dispatch_after_leaving_child(menu, settings, errors, RunMode::Play, request)};
        ASSERT_TRUE(outside);
        ASSERT_EQ(*outside, DispatchResult::Launch);
        EXPECT_EQ(request.level_handle, expected.level_handle);
        EXPECT_EQ(request.options.requested_time_scale, expected.options.requested_time_scale);
        EXPECT_EQ(request.direct, expected.direct);
    }

    EXPECT_TRUE(commands.empty());
    auto const drained{
        commands.dispatch_after_leaving_child(menu, settings, errors, RunMode::Play, request)};
    ASSERT_TRUE(drained);
    EXPECT_EQ(*drained, DispatchResult::Continue);
}

}
