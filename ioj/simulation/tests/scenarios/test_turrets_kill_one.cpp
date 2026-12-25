#include "../support/simulation_test_support.h"
#include <ioj/sim/entities/entity_frame_change.h>
#include <ioj/sim/entities/entity_tables.h>
#include <ioj/sim/lasers/sim.h>
#include <ioj/sim/testing/entity_observations.h>
#include <ioj/sim/turrets/sim.h>

#include <algorithm>
#include <memory_resource>
#include <optional>

namespace ioj::sim {
namespace {
void add_worldless_turrets(tests::SimulationScenario& data,
                           std::span<Vector3f const> const locations,
                           std::span<Team const> const teams,
                           std::int32_t const laser_damage) {
    assert(static_cast<std::int32_t>(locations.size()) == static_cast<std::int32_t>(teams.size()));
    auto const count{static_cast<std::int32_t>(locations.size())};
    for (std::int32_t i{}; i < count; ++i) {
        tests::add_turret_spawn(data,
                                locations[i],
                                {},
                                teams[i],
                                {},
                                ioj::NonNegative<std::int32_t>::make(laser_damage));
    }
}
}

auto make_turret_duel(std::int32_t const laser_damage) -> LevelSimInitData {
    tests::SimulationScenario data{tests::make_simulation_data(tests::make_fixture())};
    auto const damage{NonNegative<std::int32_t>::make(laser_damage)};
    tests::add_turret_spawn(data,
                            {190.f, -3200.f, 40.f},
                            {},
                            Team::Blue,
                            settings::PositiveHealth{Health{100000}},
                            damage);
    tests::add_turret_spawn(data, {190.f, 2280.f, 40.f}, {}, Team::Red, {}, damage);
    return std::move(data).compile();
}

TEST(WorldlessSpaceGameSimulation, TurretsSearchRequiresLineOfSight) {
    auto const config{tests::make_fixture()};
    tests::SimulationScenario data{tests::make_simulation_data(config)};
    std::vector<Vector3f> const locations{
        {{-1000.f, 0.f, 0.f}}, {{1000.f, 0.f, 0.f}}, {{1000.f, 1000.f, 0.f}}};
    std::vector<Team> const teams{Team::Blue, Team::Red, Team::Red};
    add_worldless_turrets(data, locations, teams, 0);

    auto& bounds{data.runtime.collision.entity_bounds};
    bounds.set_centre(EntityType::Mine, {});
    bounds.set_half_extents(EntityType::Mine, {100.f, 300.f, 3000.f});
    data.runtime.mine_positions = {{0.f, 0.f, 0.f}};

    tests::WorldlessSimulationTest harness{std::move(data).compile()};

    harness.simulation().start();
    harness.simulation().advance(1.0);
    auto const targets{harness.simulation().turrets().get_entities().target_ids()};
    EXPECT_EQ(3, static_cast<std::int32_t>(targets.size())) << "All turret targets are available";
    if (static_cast<std::int32_t>(targets.size()) != 3) {
        return;
    }

    EXPECT_TRUE(targets[0].is_valid()) << "Blue turret selects a visible target";
    if (targets[0].is_valid()) {
        EXPECT_LE(ioj::size(Vector3f{{1000.f, 1000.f, 0.f}} -
                            observe_live_entity(harness.simulation(), targets[0])->location),
                  1.f)
            << "Blue turret skips the blocked enemy";
    }
}

TEST(WorldlessSpaceGameSimulation, TurretsKillEnemy) {
    std::optional<ioj::sim::LevelResult> simulation_tick_zero_result;
    LevelSim simulation{
        make_turret_duel(100), *std::pmr::new_delete_resource(), simulation_tick_zero_result};
    auto const blue{simulation.entity_tables().ids(EntityType::Turret)[0]};
    auto const red{simulation.entity_tables().ids(EntityType::Turret)[1]};
    simulation.start();
    simulation.advance(3.0);

    auto const& events{simulation.read_access().frame_events()};
    ASSERT_GT(events.ticks.size(), 1U);
    EXPECT_TRUE(std::ranges::is_sorted(events.ticks, {}, &FrameEventCounts::impacts));
    EXPECT_GT(events.laser_impacts.size(), 0U);
    EXPECT_EQ(events.ticks.back().impacts, events.laser_impacts.size());
    EXPECT_EQ(events.ticks.back().deaths, 1U);
    EXPECT_EQ(events.ticks.back().turret_changes, 1U);
    ASSERT_EQ(events.deaths.size(), 1U);
    EXPECT_EQ(events.deaths.reasons()[0], DeathReason::Combat);
    EXPECT_EQ(events.deaths.victims()[0], red);
    EXPECT_EQ(events.deaths.killers()[0], blue);
    ASSERT_EQ(events.turret_changes.size(), 1U);
    EXPECT_EQ(events.turret_changes.kinds()[0], EntityFrameChangeKind::Remove);
    EXPECT_EQ(events.turret_changes.ids()[0], red);
    EXPECT_EQ(events.turret_changes.locations()[0], Vector3f{});
    EXPECT_EQ(events.turret_changes.rotations()[0], Quaternion4f{});
    EXPECT_EQ(events.turret_changes.teams()[0], Team{});

    auto const survivors{simulation.turrets().get_entities()};
    ASSERT_EQ(survivors.num(), 1);
    EXPECT_EQ(simulation.entity_tables().teams()[survivors.entity_ids()[0]], Team::Blue);
    EXPECT_EQ(simulation.entity_ledger().count_kills(Team::Blue), 1);
    EXPECT_FALSE(survivors.target_ids()[0].is_valid());
}

TEST(WorldlessSpaceGameSimulation, TurretsZeroDamage) {
    std::optional<ioj::sim::LevelResult> simulation_tick_zero_result;
    LevelSim simulation{
        make_turret_duel(0), *std::pmr::new_delete_resource(), simulation_tick_zero_result};
    auto const& turrets{simulation.turrets()};
    auto const ids{turrets.get_entities().entity_ids()};
    auto const blue{ids[0]};
    auto const red{ids[1]};
    auto const blue_health{simulation.entity_tables().healths()[blue]};
    auto const red_health{simulation.entity_tables().healths()[red]};
    simulation.start();
    simulation.advance(3.0);

    ASSERT_EQ(turrets.num_instances(), 2);
    EXPECT_EQ(simulation.entity_tables().healths()[blue], blue_health);
    EXPECT_EQ(simulation.entity_tables().healths()[red], red_health);
}

}
