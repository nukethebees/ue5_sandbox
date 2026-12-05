#include "support/simulation_test_support.h"
#include <ioj/sim/deterministic_bias.h>
#include <ioj/sim/infrastructure/economy.h>
#include <ioj/sim/ordnance/platforms.h>
#include <ioj/sim/testing/level_sim_test_access.h>

#include <memory_resource>

namespace ioj::sim::tests {
namespace missile_platform_test {
auto scenario() -> SimulationScenario {
    SimulationScenario data{make_simulation_data(make_fixture())};
    data.runtime.clock_settings.tick_rate = Frequency::make(10);
    data.runtime.clock_settings.time_scale = PositiveFinite<double>::make(1);
    data.runtime.ordnance.platform_cooldown = 0.f;
    data.runtime.ordnance.platform_start_stagger = 0.f;
    data.runtime.ordnance.platform_range = 10000.f;
    data.runtime.ordnance.platform_turn_degrees_per_second = 60.f;
    data.runtime.ordnance.platform_aim_tolerance_degrees = 5.f;
    data.runtime.economy.link_damage_per_tick = 0;
    data.runtime.entity_geometry.missile_platform_fire_socket.location = {10., 0., 0.};
    data.runtime.entity_geometry.missile_platform_power_socket.location = {0., 100., 0.};
    data.runtime.relationships.set(Team::Blue, Team::Red, TeamRelation::Hostile);
    for (auto type : EnumTraits<EntityType>::values) {
        data.runtime.collision.entity_bounds.set_centre(type, {});
        data.runtime.collision.entity_bounds.set_half_extents(type, {1.f, 1.f, 1.f});
    }
    data.entities.push_back({.id = levels::EntityId{"launcher"},
                             .archetype = levels::EntityArchetype::MissilePlatform,
                             .team = Team::Blue,
                             .position = {}});
    add_test_generator(data, {-500.f, 0.f, 0.f}, Team::Blue, 1000.f);
    return data;
}
}

TEST(MissilePlatforms, OrdersHighestValuedHostileInRangeThenFiresOnceWhenAligned) {
    auto data{missile_platform_test::scenario()};
    using Archetype = levels::EntityArchetype;
    data.entities.push_back({.id = levels::EntityId{"neutral"},
                             .archetype = Archetype::PointsFactory,
                             .team = Team::Green,
                             .position = {100., 0., 0.}});
    data.entities.push_back({.id = levels::EntityId{"outside"},
                             .archetype = Archetype::PointsFactory,
                             .team = Team::Red,
                             .position = {20000., 0., 0.}});
    data.entities.push_back({.id = levels::EntityId{"target"},
                             .archetype = Archetype::PointsFactory,
                             .team = Team::Red,
                             .position = {0., 4000., 0.}});
    data.entities.push_back({.id = levels::EntityId{"lower-value"},
                             .archetype = Archetype::Transport,
                             .team = Team::Red,
                             .position = {300., 0., 0.}});
    data.entities.push_back({.id = levels::EntityId{"rebuild"},
                             .archetype = Archetype::PowerNode,
                             .team = Team::Green,
                             .position = {2000., 3000., 0.},
                             .spawn_time_seconds = NonNegativeFinite<double>::make(.4)});

    LevelSim simulation{std::move(data).compile(), *std::pmr::new_delete_resource()};
    simulation.start();
    auto const dt{simulation.clock().tick_period()};
    simulation.advance(dt);
    auto const orders{simulation.task_manager().missile_orders()};
    ASSERT_EQ(orders.size(), 1u);
    EntityId const launcher{0, EntityType::MissilePlatform};
    EXPECT_EQ(orders.front().launcher, launcher);
    EXPECT_EQ(orders.front().target, (EntityId{2, EntityType::PointsFactory}));
    auto const heading{simulation.entity_tables()
                           .orientations.const_view<EntityType::MissilePlatform>()[launcher]};
    auto const forward{rotate_vector(heading, {1., 0., 0.})};
    EXPECT_GT(forward.y(), .09);
    EXPECT_LT(forward.y(), .12);
    for (int tick{}; tick < 10; ++tick) {
        simulation.advance(dt);
        EXPECT_TRUE(simulation.task_manager().missile_orders().empty());
        EXPECT_EQ(simulation.entity_ledger().issued_counts()[EntityType::Missile], 0u);
    }
    auto const links{simulation.read_access().economy().turret_supply_links()};
    ASSERT_EQ(links.size(), 1u);
    EXPECT_EQ(links.front().end, (Vector3f{0.f, 100.f, 0.f}));
    for (int tick{}; tick < 15; ++tick) {
        simulation.advance(dt);
    }
    EXPECT_EQ(simulation.entity_ledger().issued_counts()[EntityType::Missile], 1u);
}

TEST(MissilePlatforms, LosingPowerDiscardsChargeAndRestartsTheStaggerOnRepower) {
    auto data{missile_platform_test::scenario()};
    add_test_generator(data, {0.f, -500.f, 0.f}, Team::Blue, 1000.f);
    data.entities.back().spawn_time_seconds = NonNegativeFinite<double>::make(.6);
    auto settings{data.runtime.ordnance};
    settings.platform_cooldown = 1.f;
    settings.platform_start_stagger = .5f;
    auto const geometry{data.runtime.entity_geometry};
    LevelSim simulation{std::move(data).compile(), *std::pmr::new_delete_resource()};
    ordnance::MissilePlatforms platforms{settings, geometry, *std::pmr::new_delete_resource()};
    auto const level{simulation.read_access()};
    platforms.prepare(level, .9f);
    EXPECT_TRUE(platforms.ready().empty());
    simulation.start();
    auto const dt{simulation.clock().tick_period()};
    LevelSimTestAccess::damage_queue(simulation)
        .add(EntityId{0, EntityType::PowerNode}, 1000000, {});
    simulation.advance(dt);
    simulation.advance(dt);
    EntityId const launcher{0, EntityType::MissilePlatform};
    ASSERT_FALSE(level.economy().powered(launcher));
    platforms.prepare(level, 1.f);
    EXPECT_TRUE(platforms.ready().empty());
    simulation.advance(1.);
    ASSERT_TRUE(level.economy().powered(launcher));
    auto const delay{
        1.f +
        .5f * make_deterministic_biases(0, static_cast<int>(EntityType::MissilePlatform)).floating};
    platforms.prepare(level, delay - .01f);
    EXPECT_TRUE(platforms.ready().empty());
    platforms.prepare(level, .02f);
    ASSERT_EQ(platforms.ready().size(), 1u);
    EXPECT_EQ(platforms.ready().front().launcher, launcher);
}
}
