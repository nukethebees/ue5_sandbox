#include "../support/simulation_test_support.h"
#include <ioj/column_math.h>
#include <ioj/sim/damage_queue.h>
#include <ioj/sim/lasers/sim.h>
#include <ioj/sim/testing/entity_observations.h>
#include <ioj/sim/testing/laser_spawns.h>
#include <ioj/sim/testing/level_sim_test_access.h>

#include <cstdint>
#include <memory_resource>
#include <optional>

namespace ioj::sim {
namespace laser_lifecycle_test {
auto make_fixture(std::int32_t const target_health = 100) -> tests::SimulationScenario {
    tests::SimulationScenario data{tests::make_simulation_data(tests::make_fixture())};
    data.runtime.column_launch_count = 0;
    tests::add_capital_spawn(
        data, {-16000.f, 0.f, 0.f}, Team::Blue, 60.f, 60.f, settings::PositiveHealth{Health{100}});
    tests::add_capital_spawn(data,
                             {16000.f, 0.f, 0.f},
                             Team::Red,
                             60.f,
                             60.f,
                             settings::PositiveHealth::make(Health{target_health}));
    return data;
}

void advance_to_projectile_queue_time(LevelSim& simulation) {
    simulation.start();
    simulation.advance(0.05);
}

void queue_projectiles(LevelSim& simulation,
                       Vector3f const start,
                       Vector3f const direction,
                       float const max_distance = 20000.f,
                       std::int32_t const count = 1) {
    auto const shooter{simulation.capital_ships().get_entities().entity_ids()[0]};
    lasers::LaserSpawnRequests requests;
    for (std::int32_t i{}; i < count; ++i) {
        tests::add_laser_spawn(requests,
                               start,
                               direction_to_rotation(direction),
                               {},
                               10,
                               12000.f,
                               max_distance,
                               shooter,
                               LaserSource{Team::White, EntityType::Turret});
    }

    LevelSimTestAccess::queue_laser_spawns(simulation, requests.const_view());
}

}

TEST(WorldlessSpaceGameSimulation, LasersQueuedSpawnHitsOnLaterTick) {
    std::optional<ioj::sim::LevelResult> simulation_tick_zero_result;
    LevelSim simulation{laser_lifecycle_test::make_fixture().compile(),
                        *std::pmr::new_delete_resource(),
                        simulation_tick_zero_result};
    auto const target{simulation.capital_ships().get_entities().entity_ids()[1]};
    laser_lifecycle_test::advance_to_projectile_queue_time(simulation);
    laser_lifecycle_test::queue_projectiles(simulation, {-2000.f, 0.f, 0.f}, {1.f, 0.f, 0.f});
    simulation.advance(1.5);

    EXPECT_EQ(simulation.lasers().get_number_spawned(), 1u);
    EXPECT_EQ(simulation.lasers().num_instances(), 0);
    EXPECT_EQ(observe_entity(simulation, target)->health.value(), 90)
        << "Projectile applies damage once";
    EXPECT_EQ(simulation.entity_ledger().count_alive(), 2);
}

TEST(WorldlessSpaceGameSimulation, LaserCanHitItsInstigator) {
    std::optional<LevelResult> result;
    LevelSim simulation{
        laser_lifecycle_test::make_fixture().compile(), *std::pmr::new_delete_resource(), result};
    auto const shooter{simulation.capital_ships().get_entities().entity_ids()[0]};
    laser_lifecycle_test::advance_to_projectile_queue_time(simulation);
    laser_lifecycle_test::queue_projectiles(simulation, {-2000.f, 0.f, 0.f}, {-1.f, 0.f, 0.f});
    simulation.advance(1.5);

    EXPECT_EQ(simulation.lasers().get_number_spawned(), 1u);
    EXPECT_EQ(simulation.lasers().num_instances(), 0u);
    EXPECT_EQ(observe_entity(simulation, shooter)->health.value(), 90);
}

TEST(WorldlessSpaceGameSimulation, LasersSimultaneousHitsCauseOneDeath) {
    std::optional<ioj::sim::LevelResult> simulation_tick_zero_result;
    LevelSim simulation{laser_lifecycle_test::make_fixture(15).compile(),
                        *std::pmr::new_delete_resource(),
                        simulation_tick_zero_result};
    auto const ids{simulation.capital_ships().get_entities().entity_ids()};
    auto const shooter{ids[0]};
    auto const target{ids[1]};
    laser_lifecycle_test::advance_to_projectile_queue_time(simulation);
    laser_lifecycle_test::queue_projectiles(
        simulation, {-2000.f, 0.f, 0.f}, {1.f, 0.f, 0.f}, 20000.f, 2);
    simulation.advance(1.5);

    EXPECT_EQ(simulation.lasers().get_number_spawned(), 2u);
    EXPECT_EQ(simulation.lasers().num_instances(), 0);
    EXPECT_FALSE(entity_is_alive(simulation, target));
    EXPECT_EQ(simulation.entity_ledger().count_alive(), 1);
    EXPECT_EQ(simulation.entity_ledger().kills(shooter), 1) << "One kill is recorded";
}

TEST(WorldlessSpaceGameSimulation, LasersMissExpiresWithoutDamage) {
    std::optional<ioj::sim::LevelResult> simulation_tick_zero_result;
    LevelSim simulation{laser_lifecycle_test::make_fixture().compile(),
                        *std::pmr::new_delete_resource(),
                        simulation_tick_zero_result};
    auto const ids{simulation.capital_ships().get_entities().entity_ids()};
    auto const shooter{ids[0]};
    auto const target{ids[1]};
    laser_lifecycle_test::advance_to_projectile_queue_time(simulation);
    laser_lifecycle_test::queue_projectiles(
        simulation, {0.f, 0.f, 100000.f}, {0.f, 0.f, 1.f}, 500.f);
    simulation.advance(0.3);

    EXPECT_EQ(simulation.lasers().get_number_spawned(), 1u);
    EXPECT_EQ(simulation.lasers().num_instances(), 0);
    EXPECT_EQ(observe_entity(simulation, target)->health.value(), 100);
    EXPECT_EQ(simulation.entity_ledger().count_alive(), 2);
    EXPECT_EQ(simulation.entity_ledger().kills(shooter), 0);
}

TEST(WorldlessSpaceGameSimulation, LasersWorldBlockerConsumesProjectileWithoutEntityDamage) {
    auto data{laser_lifecycle_test::make_fixture()};
    data.runtime.collision.static_bounds.add({-1100.f, -100.f, -100.f}, {-900.f, 100.f, 100.f});
    std::optional<ioj::sim::LevelResult> simulation_tick_zero_result;
    LevelSim simulation{
        std::move(data).compile(), *std::pmr::new_delete_resource(), simulation_tick_zero_result};
    auto const ids{simulation.capital_ships().get_entities().entity_ids()};
    auto const shooter{ids[0]};
    auto const target{ids[1]};
    laser_lifecycle_test::advance_to_projectile_queue_time(simulation);
    auto const& damage{LevelSimTestAccess::damage_queue(simulation).all_events()};
    auto const initial_capacity{damage.capacity()};
    constexpr std::uint32_t projectile_count{256};
    ASSERT_LT(initial_capacity, projectile_count);
    laser_lifecycle_test::queue_projectiles(
        simulation, {-2000.f, 0.f, 0.f}, {1.f, 0.f, 0.f}, 20000.f, projectile_count);
    simulation.advance(1.5);

    EXPECT_EQ(simulation.lasers().get_number_spawned(), projectile_count);
    EXPECT_EQ(simulation.lasers().num_instances(), 0);
    EXPECT_EQ(damage.capacity(), initial_capacity);
    EXPECT_EQ(observe_entity(simulation, target)->health.value(), 100);
    EXPECT_EQ(simulation.entity_ledger().count_alive(), 2);
    EXPECT_EQ(simulation.entity_ledger().kills(shooter), 0);
}
}
