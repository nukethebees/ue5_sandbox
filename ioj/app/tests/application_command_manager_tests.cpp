#include "app/application_command.h"
#include "app/application_command_manager.h"
#include "app/application_error.h"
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

TEST(ApplicationErrors, AcknowledgementPreservesHistoryAndPendingOrder) {
    ApplicationErrors errors;
    auto const warning{errors.warn(ApplicationErrorKind::LoadLevel, "Missing level")};
    auto const fatal{errors.fatal(ApplicationErrorKind::LoadLevel, "Missing level")};
    EXPECT_NE(warning, fatal);

    auto const initial{errors.pending()};
    ASSERT_EQ(initial.size(), 2u);
    EXPECT_EQ(initial[0].severity(), ApplicationErrorSeverity::Warning);
    EXPECT_EQ(initial[1].severity(), ApplicationErrorSeverity::Fatal);
    EXPECT_EQ(initial[0].message(), initial[1].message());

    errors.acknowledge(1);
    ASSERT_EQ(errors.pending().size(), 1u);
    EXPECT_EQ(errors.pending().front().severity(), ApplicationErrorSeverity::Fatal);

    auto const latest{errors.warn(ApplicationErrorKind::SaveProfile, "Profile not saved")};
    auto const remaining{errors.pending()};
    ASSERT_EQ(remaining.size(), 2u);
    EXPECT_EQ(remaining[0].severity(), ApplicationErrorSeverity::Fatal);
    EXPECT_EQ(errors.message(remaining[0]), "Missing level");
    EXPECT_EQ(errors.message(remaining[1]), "Profile not saved");

    errors.acknowledge(remaining.size());
    EXPECT_TRUE(errors.pending().empty());
    EXPECT_EQ(errors.message(warning), "Missing level");
    EXPECT_EQ(errors.message(fatal), "Missing level");
    EXPECT_EQ(errors.message(latest), "Profile not saved");
}

TEST(ApplicationCommandManager, ConsumesBenchmarkCancellationBeforeAndDuringMeasurement) {
    PlayerSettings const settings{};
    MainMenu menu;
    for (auto context : {DispatchContext::Game, DispatchContext::Benchmark}) {
        for (auto command : {LoopControl::Quit, LoopControl::ReturnToMainMenu}) {
            SCOPED_TRACE(context == DispatchContext::Game ? "Game" : "Benchmark");
            SCOPED_TRACE(command == LoopControl::Quit ? "Quit" : "ReturnToMainMenu");
            ApplicationCommandManager commands;
            ApplicationErrors errors;
            if (command == LoopControl::Quit) {
                commands.quit();
            } else {
                commands.return_to_main_menu();
            }

            auto const result{commands.dispatch(
                context, menu, settings, errors, RunMode::Benchmark, nullptr, false, nullptr)};
            EXPECT_EQ(result, DispatchResult::Leave);
            EXPECT_TRUE(commands.empty());

            auto const pending{errors.pending()};
            ASSERT_EQ(pending.size(), 1u);
            EXPECT_EQ(pending.front().kind(), ApplicationErrorKind::BenchmarkCancelled);
            EXPECT_EQ(pending.front().severity(), ApplicationErrorSeverity::Fatal);
        }
    }
}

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
        EXPECT_FALSE(menu.activate(MenuControl::Discard, {}));
        EXPECT_FALSE(menu.navigate(MenuCommand::Back, {}));

        auto const dispatched{commands.dispatch(
            DispatchContext::Menu, menu, settings, errors, RunMode::Play, nullptr, false, nullptr)};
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
    ApplicationErrors errors;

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

    auto const dispatched{commands.dispatch(
        DispatchContext::Menu, menu, settings, errors, RunMode::Play, nullptr, false, nullptr)};
    EXPECT_EQ(dispatched, DispatchResult::Continue);
    EXPECT_EQ(menu.transaction(), SettingsTransaction::Editing);
    EXPECT_EQ(menu.page(), MainMenuItem::Video);
    EXPECT_TRUE(commands.empty());
}

TEST(ApplicationCommandManager, PreservesLaunchOrderAndPayloadsAcrossChildBoundaries) {
    ApplicationCommandManager commands;
    ApplicationErrors errors;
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
            DispatchContext::Menu, menu, settings, errors, RunMode::Play, nullptr, false, nullptr)};
        ASSERT_EQ(operation, window);
        EXPECT_EQ(menu.page(), MainMenuItem::Audio);

        auto const child{commands.dispatch(
            DispatchContext::Menu, menu, settings, errors, RunMode::Play, nullptr, false, nullptr)};
        ASSERT_EQ(child, DispatchResult::Leave);
        ASSERT_FALSE(commands.empty());

        auto const outside{commands.dispatch(DispatchContext::Outside,
                                             menu,
                                             settings,
                                             errors,
                                             RunMode::Play,
                                             nullptr,
                                             false,
                                             &request)};
        ASSERT_EQ(outside, DispatchResult::Launch);
        EXPECT_EQ(request.level_handle, expected.level_handle);
        EXPECT_EQ(request.options.requested_time_scale, expected.options.requested_time_scale);
    };
    check_launch(DispatchResult::SynchronizeResize, first);
    check_launch(DispatchResult::ToggleFullscreen, second);

    EXPECT_TRUE(commands.empty());
    auto const drained{commands.dispatch(
        DispatchContext::Outside, menu, settings, errors, RunMode::Play, nullptr, false, &request)};
    EXPECT_EQ(drained, DispatchResult::Continue);
}

}
