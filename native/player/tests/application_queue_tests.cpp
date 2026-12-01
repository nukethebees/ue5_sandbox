#include "player/application_errors.h"
#include "player/application_queue.h"
#include <ioj/menu/menu_destination.h>
#include <ioj/menu/player_menu.h>

#include <gtest/gtest.h>

namespace ioj::tests {
static_assert(ApplicationWork::storage.encoded_bits == 32);
static_assert(sizeof(ApplicationWork) == 4);

TEST(ApplicationQueue, ResolvesLeavePromptOnceAndQueuesNavigationAfterDiscard) {
    PlayerMenu menu;
    menu.select_page(MainMenuItem::Audio);
    ASSERT_TRUE(menu.settings_draft().set_setting(GameSetting::MasterVolume, 0.4f));
    auto const destination{MenuDestination::make_page(MainMenuItem::Controls)};
    ApplicationQueue queue;
    for (auto result : {SettingsPromptResult::Stay, SettingsPromptResult::Discard}) {
        ASSERT_TRUE(menu.confirm_navigation(destination));
        queue.close_settings_prompt(menu, result);
        EXPECT_FALSE(menu.activate(MenuControl::Discard, {}, {}));
        EXPECT_FALSE(menu.navigate(MenuCommand::Back, {}, {}));
        bool const leaving{result == SettingsPromptResult::Discard};
        ASSERT_EQ(queue.order.size(), leaving ? 2u : 1u);
        ASSERT_EQ(queue.order.front().kind(), LoopControl::CloseSettingsPrompt);
        auto const update{menu.close_settings_prompt(queue.order.front().close_settings_prompt())};
        EXPECT_EQ(update.target, MenuTarget{MainMenuItem::Audio});
        EXPECT_EQ(menu.settings_draft().is_dirty(), !leaving);
        if (leaving) {
            ASSERT_EQ(queue.order.back().kind(), LoopControl::Navigate);
            EXPECT_EQ(queue.order.back().navigate(), destination);
        }
        queue.finish_batch();
    }
}

TEST(ApplicationQueue, SaveCarriesPauseDestinationThroughDisplayConfirmation) {
    PlayerMenu menu;
    menu.open(MenuScreen::Pause);
    ASSERT_TRUE(menu.settings_draft().set_setting(GameSetting::MasterVolume, 0.4f));
    auto const destination{MenuDestination::make_pause_item(host::PauseMenuItem::Resume)};
    ASSERT_TRUE(menu.confirm_navigation(destination));
    ApplicationQueue queue;
    menu.set_transaction(SettingsTransaction::Saving);
    menu.set_transaction(SettingsTransaction::ConfirmDisplay);
    menu.set_transaction(SettingsTransaction::Saving);
    EXPECT_TRUE(queue.order.empty());
    queue.close_settings_prompt(menu, SettingsPromptResult::Saved);
    ASSERT_EQ(queue.order.size(), 2u);
    EXPECT_EQ(queue.order.front().close_settings_prompt(), SettingsPromptResult::Saved);
    EXPECT_EQ(queue.order.back().navigate(), destination);
}

TEST(ApplicationQueue, SaveAfterFailureOrDisplayRevertHasNoLeaveDestination) {
    for (auto interrupted : {SettingsTransaction::Saving, SettingsTransaction::ConfirmDisplay}) {
        PlayerMenu menu;
        menu.select_page(MainMenuItem::Video);
        ASSERT_TRUE(menu.settings_draft().set_setting(
            GameSetting::VSync, !menu.settings_draft().value<bool>(GameSetting::VSync)));
        ASSERT_TRUE(menu.confirm_navigation(MenuDestination::make_page(MainMenuItem::Audio)));
        menu.set_transaction(interrupted);
        menu.set_transaction(SettingsTransaction::Editing);

        ApplicationQueue queue;
        menu.set_transaction(SettingsTransaction::Saving);
        queue.close_settings_prompt(menu, SettingsPromptResult::Saved);
        ASSERT_EQ(queue.order.size(), 1u);
        ASSERT_EQ(queue.order.front().kind(), LoopControl::CloseSettingsPrompt);
        auto const update{menu.close_settings_prompt(queue.order.front().close_settings_prompt())};
        EXPECT_EQ(update.operation, MenuOperation::RefreshSettings);
        EXPECT_EQ(menu.presentation().page, MainMenuItem::Video);
    }
}

TEST(ApplicationQueue, KeepsErrorHandlesInPublicationOrderAcrossControlEvents) {
    ApplicationErrors errors;
    auto const first{errors.add(ApplicationError::OpenProfiles, "profiles")};
    auto const second{errors.add(ApplicationError::LoadLevel, "level")};

    ApplicationQueue queue;
    queue.recover_to_main_menu(second);
    queue.order.push_back(ApplicationWork::make_ready());
    queue.recover_to_main_menu(first);
    queue.complete_level({sim::SimTick{12}, Team::Blue, sim::RunEndReason::LevelCompleted});

    ASSERT_EQ(queue.order.size(), 4u);
    ASSERT_EQ(queue.order[0].kind(), LoopControl::RecoverToMainMenu);
    EXPECT_EQ(errors.message(queue.order[0].recover_to_main_menu()), "level");
    EXPECT_EQ(queue.order[1].kind(), LoopControl::Ready);
    ASSERT_EQ(queue.order[2].kind(), LoopControl::RecoverToMainMenu);
    EXPECT_EQ(errors.reason(queue.order[2].recover_to_main_menu()), ApplicationError::OpenProfiles);
    ASSERT_EQ(queue.order.back().kind(), LoopControl::Completed);

    auto const result{queue.take_pending_level_result()};
    ASSERT_TRUE(result);
    EXPECT_EQ(result->tick, sim::SimTick{12});
    EXPECT_EQ(result->winner, Team::Blue);
    queue.complete_level({sim::SimTick{}, Team::Red, sim::RunEndReason::LevelCompleted});
    queue.finish_batch();
    ASSERT_EQ(queue.order.size(), 1u);
    ASSERT_EQ(queue.order.front().kind(), LoopControl::Completed);
    auto const replacement{queue.take_level_result()};
    EXPECT_EQ(replacement.tick, sim::SimTick{});
    EXPECT_EQ(replacement.winner, Team::Red);
    EXPECT_EQ(replacement.reason, sim::RunEndReason::LevelCompleted);
    queue.finish_batch();
    EXPECT_TRUE(queue.order.empty());
    EXPECT_FALSE(queue.take_pending_level_result());
}
}
