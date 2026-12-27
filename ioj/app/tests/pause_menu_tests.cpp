#include "app/active_level.h"
#include <ioj/enum_traits.h>
#include <ioj/levels/collision_grid_geometry.h>
#include <ioj/menu/main_menu.h>
#include <ioj/sim/entities/entity_type.h>
#include <ioj/sim/levels/level_result.h>
#include <ioj/sim/levels/level_sim_init_data.h>
#include <ioj/sim/levels/level_state.h>
#include <ioj/sim/levels/run_outcome.h>

#include <gtest/gtest.h>

#include <memory_resource>
#include <optional>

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
    ActiveLevel level{*std::pmr::new_delete_resource(), {}, level_data(), initial_result};
    auto& simulation{level.simulation};
    using enum sim::LevelState;

    level.resume();
    simulation.advance(0.0);
    simulation.pause();
    level.resume();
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
    level.resume();
    auto const result{simulation.stop_run(sim::RunOutcome::make_quit())};
    ASSERT_TRUE(result);
    EXPECT_EQ(result->outcome, sim::RunOutcome::make_quit());
    EXPECT_EQ(result->tick, sim::SimTick{1});
    EXPECT_EQ(simulation.state(), Stopped);
    EXPECT_EQ(simulation.clock().get_completed_ticks().value(), 1u);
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
