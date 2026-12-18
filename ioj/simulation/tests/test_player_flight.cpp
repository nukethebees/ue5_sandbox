#include "support/simulation_test_support.h"
#include <ioj/levels/collision_grid_geometry.h>
#include <ioj/sim/collision/entity_world_bounds.h>
#include <ioj/sim/entities/entity_identity_layout.h>
#include <ioj/sim/levels/blast_kind.h>
#include <ioj/sim/levels/level_sim.h>
#include <ioj/sim/player/player_input_kind.h>
#include <ioj/sim/player/ship_laser_mode.h>
#include <ioj/sim/testing/level_sim_test_access.h>
#include <ioj/testing/math_diff.h>
#include <ioj/testing/structural_diff.h>
#include <ioj/vector_value_math.h>

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <memory_resource>
#include <optional>
#include <utility>

namespace ioj::sim::tests {
namespace player_flight_tests {
auto make_data(Rotator3d const rotation = {}) -> SimulationScenario {
    SimulationScenario data;
    data.runtime.collision.grid_spec =
        collision::ValidCollisionGridSpec{{{16, 16, 4}, {100000.f, 100000.f, 100000.f}}};
    data.runtime.lasers.n_preallocated_instances = ::ioj::NonNegative<std::int32_t>::make(16);
    data.runtime.tick_memory_capacity_bytes = 1024 * 1024;
    data.runtime.phase_memory_capacity_bytes = 1024 * 1024;
    data.runtime.clock_settings.tick_rate = ioj::Frequency::make(60.0);
    for (auto const type : EnumTraits<EntityType>::values) {
        data.runtime.collision.entity_bounds.set_half_extents(type, {{10.f, 10.f, 10.f}});
    }

    player::PlayerSpawnData spawn{};
    spawn.transform.rotation = to_quaternion(rotation);
    add_player_spawn(data, spawn);
    return data;
}

void advance_ticks(LevelSim& simulation, std::int32_t const count) {
    auto const dt{simulation.clock().tick_period()};
    for (std::int32_t tick{}; tick < count; ++tick) {
        simulation.advance(dt);
    }
}

auto player_sim(LevelSim const& simulation) -> player::Sim const& {
    auto const* const result{simulation.player_ship_simulation()};
    EXPECT_NE(result, nullptr);
    return *result;
}

auto velocity(LevelSim& simulation) -> Vector3f {
    return player_sim(simulation).physical_state().velocity;
}

}

using namespace player_flight_tests;

TEST(Mines, InitialContactsAndBlastsTriggerOncePerMineOnSuccessiveTicks) {
    auto data{make_data().compile()};
    data.mine_positions = {{10000, 0, 0}, {10005, 0, 0}, {14000, 0, 0}, {18000, 0, 0}};
    data.collision.static_bounds.add({9990, -10, -10}, {10010, 10, 10});
    std::optional<ioj::sim::LevelResult> simulation_tick_zero_result;
    LevelSim simulation{
        std::move(data), *std::pmr::new_delete_resource(), simulation_tick_zero_result};
    EXPECT_EQ(simulation.entity_ledger().count_alive(), 1);
    simulation.start();
    auto const& events{simulation.read_access().frame_events()};
    advance_ticks(simulation, 1);
    EXPECT_EQ(simulation.mine_ids().size(), 2U);
    EXPECT_TRUE(events.explosions.empty());
    simulation.pause();
    advance_ticks(simulation, 1);
    EXPECT_TRUE(events.explosions.empty());
    simulation.resume();
    advance_ticks(simulation, 1);
    EXPECT_EQ(events.explosions.size(), 2U);
    EXPECT_EQ(simulation.mine_ids().size(), 1U);
    advance_ticks(simulation, 1);
    ASSERT_EQ(events.explosions.size(), 1U);
    EXPECT_FLOAT_EQ(events.explosions[0].location.x(), 14000.f);
    EXPECT_TRUE(simulation.mine_ids().empty());
    advance_ticks(simulation, 1);
    ASSERT_EQ(events.explosions.size(), 1U);
    EXPECT_FLOAT_EQ(events.explosions[0].location.x(), 18000.f);
}

TEST(Mines, MissileAndMineDetonateOnConsecutiveTicks) {
    auto data{make_data().compile()};
    // The two overlapping mines retire before the first missile moves.
    data.mine_positions = {{600, 0, 0}, {605, 0, 0}, {1133, 0, 0}};
    data.mines.explosion.radius = PositiveFinite<float>{20.f};
    std::optional<ioj::sim::LevelResult> simulation_tick_zero_result;
    LevelSim simulation{
        std::move(data), *std::pmr::new_delete_resource(), simulation_tick_zero_result};
    std::array<EntityId, 4> targets{};
    auto const count{simulation.spatial_query_manager().collect_non_team_entities_in_range(
        simulation.entity_tables(),
        simulation.read_access().player_spatial_data(),
        {},
        Team::Red,
        5000.f,
        targets)};
    EXPECT_GE(count, 3U);
    simulation.start();
    constexpr std::array press{player::PlayerInputKind::FireSecondaryPressed};
    simulation.append_player_input({.events = press});
    advance_ticks(simulation, 1);
    auto const origin{player_sim(simulation).physical_state().transform.location.x()};
    advance_ticks(simulation, 1);
    EXPECT_EQ(simulation.missiles().num(), 0U);
    auto const& events{simulation.read_access().frame_events()};
    ASSERT_EQ(events.explosions.size(), 2U);
    advance_ticks(simulation, 1);
    ASSERT_EQ(events.explosions.size(), 2U);
    EXPECT_EQ(events.explosions.front().configuration, BlastKind::Missile);
    EXPECT_NEAR(events.explosions.front().location.x(), origin + 300.f + 50000.f / 60.f, 0.01f);
    EXPECT_TRUE(simulation.mine_ids().empty());
    EXPECT_EQ(events.explosions.back().configuration, BlastKind::Mine);
}

TEST(Mines, LaserShotTriggersNeutralMine) {
    auto data{make_data().compile()};
    data.mine_positions = {{1500, 0, 0}};
    std::optional<ioj::sim::LevelResult> simulation_tick_zero_result;
    LevelSim simulation{
        std::move(data), *std::pmr::new_delete_resource(), simulation_tick_zero_result};
    simulation.start();
    constexpr std::array press{player::PlayerInputKind::FirePressed};
    simulation.append_player_input({.events = press});
    auto const& events{simulation.read_access().frame_events()};
    for (int i{}; i < 20; ++i) {
        advance_ticks(simulation, 1);
        if (!events.laser_impacts.is_empty()) {
            break;
        }
    }
    ASSERT_TRUE(simulation.mine_ids().empty());
    EXPECT_GT(events.laser_impacts.num(), 0U);
    EXPECT_TRUE(events.explosions.empty());
    EXPECT_EQ(simulation.entity_ledger().kills(player_sim(simulation).unique_entity_id),
              KillCount{});
    advance_ticks(simulation, 1);
    EXPECT_EQ(events.explosions.size(), 1U);
}

TEST(Mines, ShipOverlapKeepsContactDamageAndSchedulesBlast) {
    auto scenario{make_data()};
    add_capital_spawn(scenario, {10000, 0, 0}, Team::Red, 999.f);
    auto inputs{std::move(scenario).compile()};
    inputs.mine_positions = {{10000, 0, 0}};
    auto const contact{inputs.collision.overlap_response.damage_per_overlap_detection.get()};
    auto const blast{inputs.mines.explosion.damage};
    std::optional<ioj::sim::LevelResult> simulation_tick_zero_result;
    LevelSim simulation{
        std::move(inputs), *std::pmr::new_delete_resource(), simulation_tick_zero_result};
    auto const id{simulation.capital_ships().get_entities().entity_ids()[0]};
    auto const& health{simulation.entity_tables()};
    auto const initial{health.healths()[team_agent_index(id)].value()};
    simulation.start();
    advance_ticks(simulation, 1);
    EXPECT_TRUE(simulation.mine_ids().empty());
    EXPECT_EQ(health.healths()[team_agent_index(id)].value(), initial - contact);
    advance_ticks(simulation, 1);
    EXPECT_EQ(health.healths()[team_agent_index(id)].value(), initial - contact - blast);
}

TEST(PlayerFlight, PlayerProjectilesClearLauncher) {
    using Input = player::PlayerInputKind;
    auto const separated{[](WorldAABB const& a, WorldAABB const& b) {
        for (int axis{}; axis < 3; ++axis) {
            if (a.max[axis] < b.min[axis] || b.max[axis] < a.min[axis]) {
                return true;
            }
        }
        return false;
    }};

    auto const fire{[&](Rotator3f rotation, ShipLaserMode mode, Input input) {
        SCOPED_TRACE(::testing::Message()
                     << rotation.pitch << ", " << rotation.yaw << ", " << to_serialized_string(mode)
                     << ", " << static_cast<int>(input));
        auto fixture{make_fixture()};
        fixture.player.transform.rotation = to_quaternion(rotation);
        fixture.player.laser_mode = mode;
        SimulationScenario data{std::move(fixture.data)};
        add_player_spawn(data, fixture.player);
        std::optional<LevelResult> result;
        LevelSim simulation{std::move(data).compile(), *std::pmr::new_delete_resource(), result};
        simulation.start();
        advance_ticks(simulation, 10);

        auto const& ship{player_sim(simulation)};
        auto const& tables{simulation.entity_tables()};
        auto const health{ship.health(tables).health};
        std::array const press{input};
        simulation.append_player_input({.events = press});
        advance_ticks(simulation, 1);
        auto const launch{ship.physical_state().transform};
        auto const forward{launch.forward()};
        EXPECT_GT(dot(velocity(simulation), forward), 0.f);

        advance_ticks(simulation, 1);
        auto const& events{simulation.read_access().frame_events()};
        EXPECT_TRUE(events.laser_impacts.is_empty());
        EXPECT_TRUE(events.explosions.empty());
        EXPECT_EQ(ship.health(tables).health, health);

        auto const& bounds{simulation.spatial_query_manager().local_entity_bounds()};
        auto const player_bounds{[&](Transform3f const& transform) {
            return collision::make_entity_world_bounds(
                bounds, EntityType::PlayerShip, transform.location, transform.rotation);
        }};
        auto const at_launch{player_bounds(launch)};
        auto const at_departure{player_bounds(ship.physical_state().transform)};
        auto const dt{static_cast<float>(simulation.clock().tick_period())};
        auto const lasers{simulation.lasers().instances()};
        auto const missiles{simulation.missiles()};
        if (input == Input::FireSecondaryPressed) {
            ASSERT_EQ(lasers.num(), 0u);
            ASSERT_EQ(missiles.num(), 1u);
            EXPECT_EQ(missiles.instigator_ids()[0], ship.unique_entity_id);
            auto const motion{tables.motion(EntityType::Missile)};
            auto const position{motion.locations()[0]};
            auto const origin{position - motion.velocities()[0] * dt};
            auto const orientation{tables.orientations(EntityType::Missile)[0]};
            auto const missile_bounds{[&](Vector3f location) {
                return collision::make_entity_world_bounds(
                    bounds, EntityType::Missile, location, orientation);
            }};
            EXPECT_GT(dot(position - origin, forward), 0.f);
            EXPECT_TRUE(separated(at_launch, missile_bounds(origin)));
            EXPECT_TRUE(separated(at_departure, missile_bounds(position)));
            return;
        }

        ASSERT_EQ(missiles.num(), 0u);
        auto const count{mode == ShipLaserMode::Single ? 1u : 2u};
        ASSERT_EQ(lasers.num(), count);
        auto const sources{lasers.instigator_ids()};
        auto const positions{lasers.locations().resolve()};
        auto const velocities{lasers.velocities().resolve()};
        for (std::uint32_t i{}; i < count; ++i) {
            EXPECT_EQ(sources[i], ship.unique_entity_id);
            auto const position{positions[i]};
            auto const origin{position - velocities[i] * dt};
            EXPECT_GT(dot(position - origin, forward), 0.f);
            EXPECT_TRUE(separated(at_launch, {origin, origin}));
            EXPECT_TRUE(separated(at_departure, {position, position}));
        }
    }};

    for (auto const rotation : {Rotator3f{},
                                Rotator3f{0.f, 30.f, 0.f},
                                Rotator3f{0.f, 45.f, 0.f},
                                Rotator3f{25.f, 45.f, 0.f}}) {
        for (auto const mode : EnumTraits<ShipLaserMode>::values) {
            fire(rotation, mode, Input::FirePressed);
        }
        fire(rotation, ShipLaserMode::Single, Input::FireSecondaryPressed);
    }
}

TEST(PlayerFlight, MissileDetonatesOnSceneryDuringMultiTickAdvance) {
    auto data{make_data().compile()};
    data.collision.static_bounds.add({1110, -100, -100}, {1150, 100, 100});
    std::optional<ioj::sim::LevelResult> simulation_tick_zero_result;
    LevelSim simulation{
        std::move(data), *std::pmr::new_delete_resource(), simulation_tick_zero_result};
    simulation.start();
    constexpr std::array press{player::PlayerInputKind::FireSecondaryPressed};
    simulation.append_player_input({.events = press});
    advance_ticks(simulation, 1);
    auto const origin{player_sim(simulation).physical_state().transform.location.x()};
    simulation.advance(2.1 * simulation.clock().tick_period());
    auto const& events{simulation.read_access().frame_events()};
    ASSERT_EQ(events.ticks.size(), 2U);
    EXPECT_EQ(events.ticks[0].explosions, 0U);
    EXPECT_EQ(events.ticks[1].explosions, 1U);
    ASSERT_EQ(events.explosions.size(), 1U);
    EXPECT_NEAR(events.explosions[0].location.x(), origin + 300.f + 50000.f / 60.f, 0.01f);
}

TEST(PlayerFlight, MissileExpirySchedulesBlastBeforeScenery) {
    auto data{make_data().compile()};
    data.missiles.lifetime = PositiveFinite<float>{0.01f};
    data.collision.static_bounds.add({1900, -100, -100}, {2000, 100, 100});
    std::optional<ioj::sim::LevelResult> simulation_tick_zero_result;
    LevelSim simulation{
        std::move(data), *std::pmr::new_delete_resource(), simulation_tick_zero_result};
    simulation.start();
    constexpr std::array press{player::PlayerInputKind::FireSecondaryPressed};
    simulation.append_player_input({.events = press});
    advance_ticks(simulation, 1);
    auto const origin{player_sim(simulation).physical_state().transform.location.x()};
    advance_ticks(simulation, 1);
    EXPECT_EQ(simulation.missiles().num(), 0U);
    EXPECT_TRUE(simulation.read_access().frame_events().explosions.empty());
    advance_ticks(simulation, 1);
    auto const& blasts{simulation.read_access().frame_events().explosions};
    ASSERT_EQ(blasts.size(), 1U);
    EXPECT_EQ(blasts.front().configuration, BlastKind::Missile);
    EXPECT_NEAR(blasts.front().location.x(), origin + 300.f + 50000.f / 60.f, 0.01f);
}

TEST(PlayerFlight, SecondaryFireRequiresNewPressAfterCooldown) {
    std::optional<ioj::sim::LevelResult> simulation_tick_zero_result;
    LevelSim simulation{
        make_data().compile(), *std::pmr::new_delete_resource(), simulation_tick_zero_result};
    simulation.start();
    constexpr std::array press{player::PlayerInputKind::FireSecondaryPressed};
    simulation.append_player_input({.events = press});
    advance_ticks(simulation, 2);
    ASSERT_EQ(simulation.missiles().num(), 1U);
    auto const first{simulation.entity_tables().locations(EntityType::Missile)[0]};
    simulation.append_player_input({.events = press});
    advance_ticks(simulation, 58);
    ASSERT_EQ(simulation.missiles().num(), 1U);
    auto const second{simulation.entity_tables().locations(EntityType::Missile)[0]};
    EXPECT_NEAR(second.x() - first.x(), 50000.f * 58.f / 60.f, 1.f);
    EXPECT_FLOAT_EQ(first.y(), second.y());
    EXPECT_FLOAT_EQ(first.z(), second.z());
    simulation.append_player_input({.events = press});
    advance_ticks(simulation, 2);
    EXPECT_EQ(simulation.missiles().num(), 2U);
}

TEST(PlayerFlight, MissileDetonatesOnImpact) {
    auto data{make_data()};
    add_capital_spawn(data, {1133, 0, 0}, Team::Blue, 999.f);
    std::optional<ioj::sim::LevelResult> simulation_tick_zero_result;
    LevelSim simulation{
        std::move(data).compile(), *std::pmr::new_delete_resource(), simulation_tick_zero_result};
    auto const id{simulation.capital_ships().get_entities().entity_ids()[0]};
    auto const initial{simulation.entity_tables().healths()[team_agent_index(id)]};
    simulation.start();
    constexpr std::array press{player::PlayerInputKind::FireSecondaryPressed};
    simulation.append_player_input({.events = press});
    advance_ticks(simulation, 2);
    EXPECT_EQ(simulation.missiles().num(), 0U);
    auto const contact_health{simulation.entity_tables().healths()[team_agent_index(id)]};
    EXPECT_LT(contact_health, initial);
    EXPECT_TRUE(simulation.read_access().frame_events().explosions.empty());
    advance_ticks(simulation, 1);
    auto const& blasts{simulation.read_access().frame_events().explosions};
    ASSERT_EQ(blasts.size(), 1U);
    EXPECT_LT(simulation.entity_tables().healths()[team_agent_index(id)], contact_health);
}

TEST(PlayerFlight, QueuedTapProducesOrderedTransitionsOnOneTick) {
    std::optional<ioj::sim::LevelResult> simulation_tick_zero_result;
    LevelSim simulation{
        make_data().compile(), *std::pmr::new_delete_resource(), simulation_tick_zero_result};
    simulation.start();
    constexpr std::array commands{player::PlayerInputKind::BoostPressed,
                                  player::PlayerInputKind::BoostPressed,
                                  player::PlayerInputKind::BoostReleased,
                                  player::PlayerInputKind::FirePressed,
                                  player::PlayerInputKind::FireReleased};
    simulation.append_player_input({.events = commands});
    simulation.advance(0.0);
    auto const& events{simulation.read_access().frame_events().player};
    EXPECT_TRUE(events.empty());
    advance_ticks(simulation, 1);
    ASSERT_EQ(events.size(), 2u);
    EXPECT_EQ(events[0], player::PlayerEventKind::BoostStarted);
    EXPECT_EQ(events[1], player::PlayerEventKind::BoostStopped);
    EXPECT_EQ(player_sim(simulation).controller_state().effective_action,
              player::BoostBrakeState::None);
    simulation.advance(0.0);
    EXPECT_TRUE(events.empty());
}

TEST(PlayerFlight, ReleaseAfter255InputsIsConsumedInOrder) {
    std::optional<ioj::sim::LevelResult> simulation_tick_zero_result;
    LevelSim simulation{
        make_data().compile(), *std::pmr::new_delete_resource(), simulation_tick_zero_result};
    simulation.start();
    std::array<player::PlayerInputKind, 256> commands;
    commands.fill(player::PlayerInputKind::BoostPressed);
    commands.back() = player::PlayerInputKind::BoostReleased;
    simulation.append_player_input({.events = commands});
    advance_ticks(simulation, 1);
    auto const& events{simulation.read_access().frame_events().player};
    ASSERT_EQ(events.size(), 2u);
    EXPECT_EQ(events.front(), player::PlayerEventKind::BoostStarted);
    EXPECT_EQ(events.back(), player::PlayerEventKind::BoostStopped);
}

TEST(PlayerFlight, LethalCommandPublishesAtResolutionAndStoppedAdvanceClearsDeaths) {
    std::optional<ioj::sim::LevelResult> simulation_tick_zero_result;
    LevelSim simulation{
        make_data().compile(), *std::pmr::new_delete_resource(), simulation_tick_zero_result};
    auto const& ship{player_sim(simulation)};
    auto const id{ship.unique_entity_id};
    simulation.add_player_health(Health{-ship.health(simulation.entity_tables()).health.value()});
    simulation.add_player_health(Health{10});

    auto const& events{simulation.read_access().frame_events()};
    simulation.advance(simulation.clock().tick_period());
    EXPECT_TRUE(ship.is_alive(simulation.entity_tables()));
    EXPECT_EQ(events.deaths.num(), 0u);

    simulation.start();
    simulation.advance(0.0);
    EXPECT_TRUE(ship.is_alive(simulation.entity_tables()));
    advance_ticks(simulation, 1);
    EXPECT_FALSE(ship.is_alive(simulation.entity_tables()));
    ASSERT_EQ(events.deaths.num(), 1u);
    EXPECT_EQ(events.deaths.victims()[0], id);
    auto const& ledger{simulation.entity_ledger()};
    EXPECT_EQ(ledger.history().death_ticks()[ledger.history_index(id)], events.base_tick);

    simulation.stop_run(RunEndReason::WorldEnd);
    EXPECT_EQ(events.deaths.num(), 1u);
    simulation.advance(0.0);
    EXPECT_EQ(events.deaths.num(), 0u);
}

TEST(PlayerFlight, HeldBoostStartsOnlyWhenBrakeReleases) {
    std::optional<ioj::sim::LevelResult> simulation_tick_zero_result;
    LevelSim simulation{
        make_data().compile(), *std::pmr::new_delete_resource(), simulation_tick_zero_result};
    simulation.start();
    auto const& events{simulation.read_access().frame_events().player};
    constexpr std::array pressed{player::PlayerInputKind::BrakePressed,
                                 player::PlayerInputKind::BoostPressed};
    simulation.append_player_input({.events = pressed});
    advance_ticks(simulation, 1);
    EXPECT_TRUE(events.empty());

    constexpr std::array released{player::PlayerInputKind::BrakeReleased};
    simulation.append_player_input({.events = released});
    advance_ticks(simulation, 1);
    ASSERT_EQ(events.size(), 1u);
    EXPECT_EQ(events.front(), player::PlayerEventKind::BoostStarted);
    advance_ticks(simulation, 1);
    EXPECT_TRUE(events.empty());
    EXPECT_EQ(player_sim(simulation).controller_state().effective_action,
              player::BoostBrakeState::Boost);
}

TEST(PlayerFlight, FlightConvergesToCruiseAndSupportsBoostAndBrake) {
    std::optional<ioj::sim::LevelResult> simulation_tick_zero_result;
    LevelSim simulation{
        make_data().compile(), *std::pmr::new_delete_resource(), simulation_tick_zero_result};
    simulation.start();
    auto const& controller{player_sim(simulation).controller_state()};
    advance_ticks(simulation, 600);
    auto const cruise_speed{size(velocity(simulation))};
    EXPECT_NEAR(cruise_speed, 12000.0, 2.0);
    EXPECT_NEAR(velocity(simulation).y(), 0.0, 1.e-6);
    EXPECT_NEAR(velocity(simulation).z(), 0.0, 1.e-6);

    simulation.append_player_input({.accelerator = 1.f});
    EXPECT_EQ(controller.effective_action, player::BoostBrakeState::None);
    advance_ticks(simulation, 180);
    EXPECT_EQ(controller.effective_action, player::BoostBrakeState::Boost);
    EXPECT_GT(size(velocity(simulation)), cruise_speed);
    EXPECT_LT(player_sim(simulation).energy(), 1.f);

    simulation.append_player_input({});
    advance_ticks(simulation, 1);
    auto const energy_before_brake{player_sim(simulation).energy()};
    constexpr std::array brake{player::PlayerInputKind::BrakePressed};
    simulation.append_player_input({.events = brake});
    advance_ticks(simulation, 180);
    EXPECT_LT(size(velocity(simulation)), cruise_speed);
    EXPECT_LT(player_sim(simulation).energy(), energy_before_brake);
}

TEST(PlayerFlight, FlightEmergencyBrakeIsStrongerThanNormalBrake) {
    std::optional<ioj::sim::LevelResult> normal_tick_zero_result;
    LevelSim normal{
        make_data().compile(), *std::pmr::new_delete_resource(), normal_tick_zero_result};
    std::optional<ioj::sim::LevelResult> emergency_tick_zero_result;
    LevelSim emergency{
        make_data().compile(), *std::pmr::new_delete_resource(), emergency_tick_zero_result};
    normal.start();
    emergency.start();
    advance_ticks(normal, 600);
    advance_ticks(emergency, 600);

    constexpr std::array brake{player::PlayerInputKind::BrakePressed};
    normal.append_player_input({.events = brake});
    constexpr std::array emergency_brake{player::PlayerInputKind::EmergencyBrakePressed};
    emergency.append_player_input({.events = emergency_brake});
    advance_ticks(normal, 30);
    advance_ticks(emergency, 30);

    EXPECT_LT(size(velocity(emergency)), size(velocity(normal)));
}

TEST(PlayerFlight, FlightTurnsLevelsRollAndRecoversBoostEnergy) {
    std::optional<ioj::sim::LevelResult> simulation_tick_zero_result;
    LevelSim simulation{make_data({0.0, 0.0, 30.0}).compile(),
                        *std::pmr::new_delete_resource(),
                        simulation_tick_zero_result};
    simulation.start();
    auto const& ship{player_sim(simulation)};
    auto const& physical{ship.physical_state()};
    simulation.append_player_input({.pitch = 0.25f, .yaw = 0.5f});
    advance_ticks(simulation, 30);
    auto const turn{physical.transform.rotator()};
    EXPECT_NEAR(turn.pitch, -0.986, 0.01);
    EXPECT_NEAR(turn.yaw, 16.742, 0.01);
    EXPECT_NEAR(turn.roll, 29.822, 0.01);
    EXPECT_NEAR(
        dot(physical.velocity, physical.transform.forward()), size(physical.velocity), 0.01);

    constexpr std::array boost{player::PlayerInputKind::BoostPressed};
    simulation.append_player_input({.events = boost});
    advance_ticks(simulation, 120);
    EXPECT_NEAR(ship.energy(), 0.5f, 0.001f);
    EXPECT_NEAR(physical.transform.rotator().roll, 14.655, 0.01);
    EXPECT_NEAR(size(physical.velocity), 30000.0, 0.1);

    advance_ticks(simulation, 120);
    EXPECT_NEAR(ship.energy(), 0.f, 0.005f);
    constexpr std::array release{player::PlayerInputKind::BoostReleased};
    simulation.append_player_input({.events = release});
    advance_ticks(simulation, 420);
    EXPECT_NEAR(ship.energy(), 1.f, 0.001f);
    EXPECT_NEAR(size(physical.velocity), 11941.77, 1.0);
    EXPECT_NEAR(physical.transform.rotator().roll, 0.0, 0.001);
}

}
