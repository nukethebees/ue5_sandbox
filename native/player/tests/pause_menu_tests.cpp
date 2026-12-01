#include "player/level_controls.h"
#include "player/native_endpoint.h"
#include <ioj/bridge/level_frame.h>
#include <ioj/host/messages.h>
#include <ioj/levels/control_context.h>
#include <ioj/memory/bump_resource.h>
#include <ioj/menu/player_menu.h>
#include <ioj/presentation/level_init.h>
#include <ioj/sim/levels/level_sim.h>

#include <sbx/memory_resource.h>

#include <gtest/gtest.h>

#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>

namespace ioj::tests {
namespace {
auto level_data() -> sim::LevelSimInitData {
    sim::LevelSimInitData data{};
    data.collision.grid_spec = {{4, 4, 4}, {{1000.f, 1000.f, 1000.f}}};
    for (auto type : EnumTraits<sim::EntityType>::values) {
        data.collision.entity_bounds.set_half_extents(type, {{10.f, 10.f, 10.f}});
    }
    data.tick_memory_capacity_bytes = 65536;
    data.phase_memory_capacity_bytes = 65536;
    return data;
}
}
TEST(PauseMenu, CloseMessagesCarryTheirRequestedContextsInOrder) {
    host::NativeEndpoint endpoint;
    endpoint.close_pause(levels::ControlContext::Player);
    endpoint.close_pause(levels::ControlContext::Observer);

    auto const messages{endpoint.messages()};
    ASSERT_EQ(messages.order.size(), 2u);
    ASSERT_EQ(messages.resume_contexts.size(), 2u);
    for (auto const handle : messages.order) {
        ASSERT_EQ(handle.kind, host::NativeMessageKind::ClosePause);
        ASSERT_LT(handle.index, messages.resume_contexts.size());
    }
    EXPECT_EQ(messages.resume_contexts[messages.order[0].index], levels::ControlContext::Player);
    EXPECT_EQ(messages.resume_contexts[messages.order[1].index], levels::ControlContext::Observer);
}
TEST(PauseMenu, ImmediateResumeWaitsOnlyForTheQueuedSimulationPause) {
    memory::BumpResource arena{2 * 1024 * 1024, *sbx::memory::mimalloc_resource()};
    sim::LevelSim simulation{level_data(), arena};
    LevelControls level{simulation, levels::ControlContext::Player, levels::LaunchMode::Running};
    using enum sim::LevelState;
    level.set_simulation_mode(levels::LaunchMode::Running);
    simulation.advance(0.0);
    level.set_simulation_mode(levels::LaunchMode::Paused);
    level.set_simulation_mode(levels::LaunchMode::Running);
    EXPECT_EQ(simulation.state(), Running);
    auto const period{simulation.clock().tick_period()};
    simulation.advance(period);
    ASSERT_EQ(simulation.state(), Paused);
    EXPECT_EQ(simulation.requested_state(), Running);
    EXPECT_EQ(simulation.clock().get_completed_ticks().value(), 0u);
    simulation.advance(period);
    EXPECT_EQ(simulation.state(), Running);
    EXPECT_EQ(simulation.clock().get_completed_ticks().value(), 1u);

    level.set_simulation_mode(levels::LaunchMode::Paused);
    level.set_simulation_mode(levels::LaunchMode::Running);
    auto const result{simulation.stop_run(sim::RunEndReason::WorldEnd)};
    ASSERT_TRUE(result);
    EXPECT_EQ(result->reason, sim::RunEndReason::WorldEnd);
    EXPECT_EQ(simulation.state(), Stopped);
    EXPECT_EQ(simulation.clock().get_completed_ticks().value(), 1u);
}
TEST(LevelLifetime, QueuedSetupSurvivesPublicationAndBorrowsTheLevelPath) {
    static_assert(!std::is_reference_v<decltype(presentation::LevelInit::setup)>);
    memory::BumpResource arena{2 * 1024 * 1024, *sbx::memory::mimalloc_resource()};
    sim::LevelSim simulation{level_data(), arena};
    std::string const source_path{"LevelScripts/Étoile/level.scm"};
    host::NativeEndpoint endpoint;
    auto const publish = [&] {
        presentation::LevelPresentationSetup setup{};
        setup.source_path = source_path;
        setup.laser_reserve = 42;
        endpoint.initialize_level(
            {bridge::level_init(setup, simulation), bridge::level_frame(simulation)});
    };
    publish();

    auto const messages{endpoint.messages()};
    ASSERT_EQ(messages.initializations.size(), 1u);
    auto const& setup{messages.initializations.front().level.setup};
    EXPECT_EQ(setup.laser_reserve, 42);
    EXPECT_EQ(setup.source_path, source_path);
    EXPECT_EQ(setup.source_path.data(), source_path.data());
}

TEST(LevelLifetime, ReusesArenaAcrossSuccessAndConstructionFailure) {
    memory::BumpResource arena{2 * 1024 * 1024, *sbx::memory::mimalloc_resource()};
    auto run = [&](sim::LevelSimInitData data) {
        memory::BumpResourceScope const scope{arena};
        sim::LevelSim simulation{std::move(data), arena};
        EXPECT_EQ(simulation.state(), sim::LevelState::Paused);
        simulation.stop_run(sim::RunEndReason::WorldEnd);
        return arena.used_bytes();
    };
    auto const first{run(level_data())};
    EXPECT_GT(first, 0u);
    EXPECT_EQ(arena.used_bytes(), 0u);
    EXPECT_EQ(run(level_data()), first);

    auto invalid{level_data()};
    invalid.phase_memory_capacity_bytes = 0;
    EXPECT_THROW(run(std::move(invalid)), std::invalid_argument);
    EXPECT_EQ(arena.used_bytes(), 0u);
    EXPECT_EQ(run(level_data()), first);
    EXPECT_EQ(arena.used_bytes(), 0u);
}
TEST(PauseMenu, PausedLaunchPointerSelectionAndOptionsLeaveConfirmation) {
    PlayerMenu menu;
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
    EXPECT_TRUE(menu.presentation().navigation_blocked());
    EXPECT_FALSE(menu.select_pause_item(Resume));
    EXPECT_EQ(menu.dismiss_settings_prompt(), destination);
    menu.close_settings_prompt(SettingsPromptResult::Discard);
    EXPECT_EQ(menu.presentation().focus.pause_item(), Quit);
    EXPECT_FALSE(menu.confirm_navigation(destination));
}
}
