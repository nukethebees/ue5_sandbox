#include "app/application_command_manager.h"
#include "app/ioj_to_unreal_messages.h"
#include "app/launch_request.h"
#include <ioj/bridge/level_frame.h>
#include <ioj/input/input_actions.h>
#include <ioj/levels/collision_grid_geometry.h>
#include <ioj/menu/main_menu.h>
#include <ioj/menu/menu_destination.h>
#include <ioj/presentation/level_init.h>
#include <ioj/settings/game_setting.h>
#include <ioj/settings/player_settings.h>
#include <ioj/sim/levels/level_result.h>
#include <ioj/sim/levels/level_sim.h>
#include <ioj/sim/levels/level_sim_init_data.h>
#include <ioj/sim/levels/level_state.h>
#include <ioj/sim/levels/run_outcome.h>

#include <gtest/gtest.h>

#include <chrono>
#include <memory_resource>
#include <optional>
#include <string>
#include <type_traits>
#include <utility>

namespace ioj::tests {
namespace {
auto level_data() -> sim::LevelSimInitData {
    sim::LevelSimInitData data{};
    data.collision.grid_spec = sim::ValidCollisionGridSpec{{{4, 4, 4}, {1000.f, 1000.f, 1000.f}}};
    for (auto type : EnumTraits<sim::EntityType>::values) {
        data.collision.entity_bounds.set_half_extents(type, {{10.f, 10.f, 10.f}});
    }

    return data;
}
}
TEST(PauseMenu, ImmediateResumeWaitsOnlyForTheQueuedSimulationPause) {
    std::optional<sim::LevelResult> initial_result;
    sim::LevelSim simulation{level_data(), *std::pmr::new_delete_resource(), initial_result};
    using enum sim::LevelState;

    simulation.resume();
    simulation.advance(0.0);
    simulation.pause();
    simulation.resume();
    EXPECT_EQ(simulation.state(), Running);
    auto const period{simulation.clock().tick_period()};
    simulation.advance(period);
    ASSERT_EQ(simulation.state(), Paused);
    EXPECT_EQ(simulation.requested_state(), Running);
    EXPECT_EQ(simulation.clock().get_completed_ticks().value(), 0u);
    simulation.advance(period);
    EXPECT_EQ(simulation.state(), Running);
    EXPECT_EQ(simulation.clock().get_completed_ticks().value(), 1u);

    simulation.pause();
    simulation.resume();
    auto const result{simulation.stop_run(sim::RunOutcome::make_quit())};
    ASSERT_TRUE(result);
    EXPECT_EQ(result->outcome, sim::RunOutcome::make_quit());
    EXPECT_EQ(result->tick, sim::SimTick{1});
    EXPECT_EQ(simulation.state(), Stopped);
    EXPECT_EQ(simulation.clock().get_completed_ticks().value(), 1u);
}

TEST(ApplicationCommandManager, PauseMenuExitsLeaveTheCommandForTheOuterSession) {
    PlayerSettings const settings{};
    std::optional<sim::LevelResult> initial_result;
    sim::LevelSim simulation{level_data(), *std::pmr::new_delete_resource(), initial_result};
    std::chrono::steady_clock::time_point previous_frame{};
    ASSERT_FALSE(initial_result);

    using enum host::PauseMenuItem;
    for (auto item : {LevelSelect, Quit}) {
        MainMenu menu;
        menu.open(MenuScreen::Pause);
        ApplicationCommandManager commands;
        commands.navigate(MenuDestination::make_pause_item(item));
        auto const game{commands.dispatch(
            DispatchContext::Game, menu, settings, &simulation, &previous_frame, true, nullptr)};
        ASSERT_EQ(game, DispatchResult::Leave);
        ASSERT_FALSE(commands.empty());

        LaunchRequest request;
        auto const outside{commands.dispatch(
            DispatchContext::Outside, menu, settings, nullptr, nullptr, false, &request)};
        if (item == LevelSelect) {
            EXPECT_EQ(outside, DispatchResult::Continue);
            EXPECT_EQ(menu.screen(), MenuScreen::Main);
            EXPECT_TRUE(commands.empty());
        } else {
            EXPECT_EQ(outside, DispatchResult::Leave);
        }
    }
}

TEST(PauseMenu, SaveResumesAfterClosingSettingsPrompt) {
    std::optional<sim::LevelResult> initial_result;
    sim::LevelSim simulation{level_data(), *std::pmr::new_delete_resource(), initial_result};
    std::chrono::steady_clock::time_point previous_frame{};
    ASSERT_EQ(simulation.requested_state(), sim::LevelState::Paused);

    ApplicationCommandManager commands;
    PlayerSettings const settings{};
    MainMenu menu;
    menu.open(MenuScreen::Pause);
    ASSERT_TRUE(menu.settings_draft().set_setting(GameSetting::MasterVolume, 0.4f));
    ASSERT_TRUE(
        menu.confirm_navigation(MenuDestination::make_pause_item(host::PauseMenuItem::Resume)));
    menu.set_transaction(SettingsTransaction::Saving);
    commands.close_settings_prompt(menu, SettingsPromptResult::Saved);
    ASSERT_EQ(menu.transaction(), SettingsTransaction::Closing);

    auto const dispatched{commands.dispatch(
        DispatchContext::Game, menu, settings, &simulation, &previous_frame, true, nullptr)};
    EXPECT_EQ(dispatched, DispatchResult::Continue);
    EXPECT_EQ(menu.transaction(), SettingsTransaction::Editing);
    EXPECT_EQ(menu.screen(), MenuScreen::Closed);
    EXPECT_EQ(simulation.requested_state(), sim::LevelState::Running);
    EXPECT_TRUE(commands.empty());
}

TEST(LevelFrame, EmptyLevelExposesEmptyViewsWithoutAllocatingColumns) {
    auto data{level_data()};
    data.lasers.n_preallocated_instances = {};
    std::optional<sim::LevelResult> initial_result;
    sim::LevelSim simulation{std::move(data), *std::pmr::new_delete_resource(), initial_result};
    bridge::LevelFrameStorage storage;
    auto const frame{bridge::level_frame(simulation, storage)};

    EXPECT_FALSE(frame.player);
    for (auto const& batch : frame.agents) {
        EXPECT_TRUE(batch.ids.empty());
        EXPECT_EQ(batch.num(), 0u);
        EXPECT_TRUE(batch.healths.empty());
        EXPECT_EQ(batch.healths.data(), nullptr);
        EXPECT_TRUE(batch.teams.empty());
        EXPECT_EQ(batch.teams.data(), nullptr);
    }

    EXPECT_EQ(frame.fighter_aim.size(), 0u);
    EXPECT_EQ(frame.fighter_aim.xs(), nullptr);
    EXPECT_EQ(frame.missile_directions.size(), 0u);
    EXPECT_EQ(frame.missile_directions.xs(), nullptr);
    EXPECT_TRUE(frame.lasers.sources.empty());
    EXPECT_EQ(frame.lasers.sources.data(), nullptr);
    EXPECT_TRUE(frame.events.victims.empty());
}

TEST(LevelLifetime, QueuedSetupSurvivesPublicationAndBorrowsTheLevelPath) {
    static_assert(!std::is_reference_v<decltype(presentation::LevelInit::setup)>);
    std::optional<ioj::sim::LevelResult> simulation_tick_zero_result;
    bridge::LevelFrameStorage frame_storage;
    sim::LevelSim simulation{
        level_data(), *std::pmr::new_delete_resource(), simulation_tick_zero_result};
    std::string const source_path{"LevelScripts/Étoile/level.scm"};
    host::IojToUnrealMessages ioj_to_unreal;
    auto const publish = [&] {
        presentation::LevelPresentationSetup setup{};
        setup.source_path = source_path;
        setup.laser_reserve = 42;
        ioj_to_unreal.initialize_level({bridge::level_init(setup, simulation),
                                        bridge::level_frame(simulation, frame_storage)});
    };
    publish();

    auto const messages{ioj_to_unreal.view()};
    ASSERT_EQ(messages.initializations.size(), 1u);
    auto const& setup{messages.initializations.front().level.setup};
    EXPECT_EQ(setup.laser_reserve, 42);
    EXPECT_EQ(setup.source_path, source_path);
    EXPECT_EQ(setup.source_path.data(), source_path.data());
}

TEST(PauseMenu, PausedLaunchPointerSelectionAndOptionsLeaveConfirmation) {
    MainMenu menu;
    using enum host::PauseMenuItem;
    menu.open(MenuScreen::Pause);
    EXPECT_TRUE(menu.select_pause_item(Controls));
    EXPECT_EQ(menu.navigate_pause(MenuCommand::Accept), Controls);
    menu.select_page(MainMenuItem::Controls);
    menu.select(menu.primary_target({}));
    EXPECT_TRUE(menu.settings_draft().set_setting(GameSetting::MasterVolume, 0.4f));
    EXPECT_TRUE(menu.select_pause_item(Quit));
    auto const destination{MenuDestination::make_pause_item(Quit)};
    EXPECT_TRUE(menu.confirm_navigation(destination));
    EXPECT_TRUE(menu.navigation_blocked());
    EXPECT_FALSE(menu.select_pause_item(Resume));
    EXPECT_EQ(menu.dismiss_settings_prompt(), destination);
    menu.close_settings_prompt(SettingsPromptResult::Discard);
    EXPECT_EQ(menu.focus().pause_item(), Quit);
    EXPECT_FALSE(menu.confirm_navigation(destination));
}
}
