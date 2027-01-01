#include <ioj/bridge/level_frame.h>
#include <ioj/levels/collision_grid_geometry.h>
#include <ioj/presentation/level_init.h>
#include <ioj/sim/levels/level_result.h>
#include <ioj/sim/levels/level_sim.h>
#include <ioj/sim/levels/level_sim_init_data.h>
#include <ioj/sim/levels/level_state.h>
#include <ioj/sim/levels/run_outcome.h>

#include <gtest/gtest.h>

#include <optional>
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
    sim::LevelSim simulation{level_data(), initial_result};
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

TEST(LevelFrame, EmptyLevelExposesEmptyViewsWithoutAllocatingColumns) {
    auto data{level_data()};
    data.lasers.n_preallocated_instances = {};
    std::optional<sim::LevelResult> initial_result;
    sim::LevelSim simulation{std::move(data), initial_result};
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
}
