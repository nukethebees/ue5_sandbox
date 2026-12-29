#include "support/collision_agent_storage.h"
#include "support/simulation_test_support.h"
#include <ioj/levels/collision_grid_geometry.h>
#include <ioj/sim/entities/entity_death_info.h>
#include <ioj/sim/explosions/explosions.h>
#include <ioj/sim/health_manager.h>
#include <ioj/sim/missiles/missiles.h>
#include <ioj/sim/player/player_input_kind.h>
#include <ioj/sim/testing/entity_observations.h>
#include <ioj/sim/time/sim_clock.h>

#include <array>
#include <memory_resource>
#include <optional>

namespace ioj::sim::tests::tick_phases {

auto make_world() -> SimulationScenario {
    SimulationScenario data{};
    data.runtime.clock_settings.tick_rate = ioj::Frequency::make(10.0);
    data.runtime.collision.grid_spec =
        ValidCollisionGridSpec{{{16, 16, 4}, {1000.f, 1000.f, 1000.f}}};
    data.runtime.collision.overlap_response.damage_per_overlap_detection =
        ioj::Positive<std::int32_t>{25};

    for (auto const type : EnumTraits<EntityType>::values) {
        data.runtime.collision.entity_bounds.set_half_extents(type, {{10.f, 10.f, 10.f}});
    }

    return data;
}

void add_moving_player(SimulationScenario& data) {
    player::PlayerSpawnData spawn{};
    spawn.config.cruise_speed = NonNegativeFinite<float>::make(0.f);
    // Keep every shot alive and inside the grid for the three-second observation window.
    spawn.config.laser.projectile_speed = PositiveFinite<float>::make(1000.f);
    spawn.health = {Health{100}, Health{100}};
    spawn.team = Team::Green;

    add_player_spawn(data, spawn);
}

TEST(TickPhases, CompletedBurstsStopUntilTheNextFirePress) {
    for (auto const rate : {ShipTriggerMode::Single, ShipTriggerMode::Burst3}) {
        auto data{make_world()};
        add_moving_player(data);
        data.runtime.player->laser_trigger_mode = rate;
        data.runtime.player->config.laser.fire_cooldown =
            ::ioj::NonNegativeFinite<float>::make(0.05f);

        std::optional<ioj::sim::LevelResult> simulation_tick_zero_result;
        LevelSim simulation{std::move(data).compile(),
                            *std::pmr::new_delete_resource(),
                            simulation_tick_zero_result};

        simulation.start();
        constexpr std::array fire_input{player::PlayerInputKind::FirePressed};
        simulation.append_player_input({.events = fire_input});
        simulation.advance(1.0);

        auto const shots{rate == ShipTriggerMode::Single ? 1u : 3u};
        EXPECT_EQ(simulation.lasers().num_instances(), shots);
        simulation.advance(1.0);
        EXPECT_EQ(simulation.lasers().num_instances(), shots);

        simulation.append_player_input({.events = fire_input});
        simulation.advance(1.0);
        EXPECT_EQ(simulation.lasers().num_instances(), shots * 2);
    }
}

TEST(TickPhases, AutomaticFireContinuesUntilReleased) {
    auto data{make_world()};
    add_moving_player(data);
    data.runtime.player->laser_trigger_mode = ShipTriggerMode::FullAuto;
    data.runtime.player->config.laser.fire_cooldown = ::ioj::NonNegativeFinite<float>::make(0.05f);

    std::optional<ioj::sim::LevelResult> simulation_tick_zero_result;
    LevelSim simulation{
        std::move(data).compile(), *std::pmr::new_delete_resource(), simulation_tick_zero_result};

    simulation.start();
    constexpr std::array fire_input{player::PlayerInputKind::FirePressed};
    simulation.append_player_input({.events = fire_input});
    simulation.advance(1.0);
    EXPECT_GT(simulation.lasers().num_instances(), 3u);

    constexpr std::array release_input{player::PlayerInputKind::FireReleased};
    simulation.append_player_input({.events = release_input});
    simulation.advance(1.0);
    auto const shots{simulation.lasers().num_instances()};
    simulation.advance(1.0);
    EXPECT_EQ(simulation.lasers().num_instances(), shots);
}

TEST(TickPhases, CarrierSpawnClearsTheCarrier) {
    auto data{make_world()};

    add_capital_spawn(data,
                      {},
                      Team::Green,
                      0.f,
                      60.f,
                      ioj::settings::PositiveHealth::make(ioj::sim::Health{100}));
    add_capital_spawn(data,
                      {{2000.f, 0.f, 0.f}},
                      Team::White,
                      60.f,
                      60.f,
                      ioj::settings::PositiveHealth::make(ioj::sim::Health{100}));
    data.runtime.column_launch_count = 1;
    data.runtime.fighters.health = ::ioj::settings::PositiveHealth::make(Health{100});
    data.runtime.fighters.speed = 0.f;

    std::optional<ioj::sim::LevelResult> simulation_tick_zero_result;
    LevelSim simulation{
        std::move(data).compile(), *std::pmr::new_delete_resource(), simulation_tick_zero_result};

    auto const clk_period{simulation.clock().tick_period()};

    simulation.start();
    simulation.advance(clk_period);
    simulation.advance(clk_period);

    auto const& fighters{simulation.fighters().entities()};
    ASSERT_EQ(fighters.size(), 1);
    auto const fighter{fighters.entity_ids()[0]};
    EXPECT_TRUE(entity_is_alive(simulation, fighter));
    EXPECT_EQ(observe_entity(simulation, fighter)->health.value(), 100);

    auto const parent{simulation.capital_ships().get_entities().entity_ids()[0]};
    EXPECT_EQ(observe_entity(simulation, parent)->health.value(), 100);
}

TEST(TickPhases, DeathCannotBeHealed) {
    CollisionAgentStorage agents;
    auto const player{agents.spawn(EntityType::PlayerShip)};
    auto& memory{*std::pmr::new_delete_resource()};
    Missiles missiles{memory, {}, SimClock{}};
    ExplosionSystem explosions;
    HealthManager manager;
    EntityDeathInfo deaths;
    HealthManager::Removals removals;
    auto const resolve{[&](SimTick tick) {
        manager.resolve_changes(
            agents.entity_tables, agents.ledger, missiles, explosions, tick, deaths, removals);
    }};

    auto const& health{agents.entity_tables.healths()[player]};
    manager.add_change(player, 25, {});
    manager.add_change(player, 0, {});
    resolve(SimTick{});
    EXPECT_EQ(health, Health{125});
    resolve(SimTick{1});
    EXPECT_EQ(health, Health{125});
    EXPECT_EQ(deaths.size(), 0U);

    manager.add_change(player, -125, {});
    manager.add_change(player, 100, {});
    resolve(SimTick{2});
    EXPECT_EQ(health, Health{0});
    manager.add_change(player, 100, {});
    resolve(SimTick{3});
    EXPECT_EQ(health, Health{0});
    ASSERT_EQ(deaths.size(), 1U);
    EXPECT_EQ(deaths.victims()[0], player);
    ASSERT_EQ(removals[EntityType::PlayerShip].size(), 1U);
    EXPECT_EQ(removals[EntityType::PlayerShip].front(), player);
}

}
