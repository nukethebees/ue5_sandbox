#include "support/simulation_test_support.h"
#include <ioj/bridge/level_frame.h>
#include <ioj/levels/collision_grid_geometry.h>
#include <ioj/sim/entities/entity_tables.h>
#include <ioj/sim/entities/health_type.h>
#include <ioj/sim/entities/ship_health.h>
#include <ioj/sim/lasers/laser_source.h>
#include <ioj/sim/levels/blast_kind.h>
#include <ioj/sim/levels/explosion_event.h>
#include <ioj/sim/levels/level_sim.h>
#include <ioj/sim/levels/run_outcome.h>
#include <ioj/sim/player/player_input_kind.h>
#include <ioj/sim/player/ship_laser_mode.h>
#include <ioj/sim/vector_projections.h>
#include <ioj/vector_value_math.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <memory_resource>
#include <optional>
#include <span>
#include <utility>

namespace ioj::sim::tests {
namespace player_flight_tests {
auto make_data(Rotator3d const rotation = {}) -> SimulationScenario {
    SimulationScenario data;
    data.runtime.collision.grid_spec =
        ValidCollisionGridSpec{{{16, 16, 4}, {100000.f, 100000.f, 100000.f}}};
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
    return velocities(simulation.entity_tables().motion(EntityType::PlayerShip))[0];
}

}

using namespace player_flight_tests;

TEST(Mines, InitialContactsAndBlastsTriggerOncePerMineOnSuccessiveTicks) {
    auto data{make_data().compile()};
    data.mine_positions = {{10000, 0, 0}, {10005, 0, 0}, {14000, 0, 0}, {18000, 0, 0}};
    std::optional<ioj::sim::LevelResult> simulation_tick_zero_result;
    LevelSim simulation{
        std::move(data), *std::pmr::new_delete_resource(), simulation_tick_zero_result};
    EXPECT_EQ(simulation.entity_ledger().count_alive(), 1);
    simulation.start();
    auto const& events{simulation.frame_events()};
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
    data.mine_positions = {{300, 0, 0}, {305, 0, 0}, {833, 0, 0}};
    data.mines.explosion.radius = PositiveFinite<float>{20.f};
    std::optional<ioj::sim::LevelResult> simulation_tick_zero_result;
    LevelSim simulation{
        std::move(data), *std::pmr::new_delete_resource(), simulation_tick_zero_result};
    simulation.start();
    constexpr std::array press{player::PlayerInputKind::FireSecondaryPressed};
    simulation.append_player_input({.events = press});
    advance_ticks(simulation, 1);
    auto const origin{simulation.entity_tables().locations(EntityType::PlayerShip)[0].x()};
    advance_ticks(simulation, 1);
    EXPECT_EQ(simulation.missiles().size(), 0U);
    auto const& events{simulation.frame_events()};
    ASSERT_EQ(events.explosions.size(), 2U);
    advance_ticks(simulation, 1);
    ASSERT_EQ(events.explosions.size(), 2U);

    auto const missile{
        std::ranges::find(events.explosions, BlastKind::Missile, &ExplosionEvent::configuration)};
    ASSERT_NE(missile, events.explosions.end());
    EXPECT_NEAR(missile->location.x(), origin + 50000.f / 60.f, 0.01f);
    EXPECT_TRUE(simulation.mine_ids().empty());
    EXPECT_TRUE(
        std::ranges::contains(events.explosions, BlastKind::Mine, &ExplosionEvent::configuration));
}

TEST(Mines, LaserShotTriggersNeutralMine) {
    auto data{make_data().compile()};
    data.mine_positions = {{1500, 0, 0}};
    std::optional<ioj::sim::LevelResult> simulation_tick_zero_result;
    LevelSim simulation{
        std::move(data), *std::pmr::new_delete_resource(), simulation_tick_zero_result};
    auto const player_id{player_sim(simulation).entity_id()};
    simulation.start();
    constexpr std::array press{player::PlayerInputKind::FirePressed};
    simulation.append_player_input({.events = press});
    auto const& events{simulation.frame_events()};
    for (int i{}; i < 20; ++i) {
        advance_ticks(simulation, 1);
        if (events.laser_impacts.size() != 0) {
            break;
        }
    }
    ASSERT_TRUE(simulation.mine_ids().empty());
    ASSERT_GT(events.laser_impacts.size(), 0U);
    LaserSource const source{simulation.entity_tables().teams()[player_id], EntityType::PlayerShip};
    for (auto const impact_source :
         std::span{events.laser_impacts.sources(), events.laser_impacts.size()}) {
        EXPECT_EQ(impact_source, source);
    }

    EXPECT_TRUE(events.explosions.empty());
    EXPECT_EQ(simulation.entity_ledger().kills(player_id), KillCount{});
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
    auto const& healths{simulation.entity_tables().healths()};
    auto const initial{healths[id].value()};
    simulation.start();
    advance_ticks(simulation, 1);
    EXPECT_TRUE(simulation.mine_ids().empty());
    EXPECT_EQ(healths[id].value(), initial - contact);
    advance_ticks(simulation, 1);
    EXPECT_EQ(healths[id].value(), initial - contact - blast);
}

TEST(PlayerFlight, PlayerProjectilesClearLauncher) {
    using Input = player::PlayerInputKind;
    auto const fire{[](ShipLaserMode mode, Input input, float heading, float yaw = 0.f) {
        SCOPED_TRACE(to_serialized_string(mode));
        auto fixture{make_fixture()};
        fixture.player.transform.rotation = to_quaternion(Rotator3f{0.f, heading, 0.f});
        fixture.player.laser_mode = mode;
        SimulationScenario data{std::move(fixture.data)};
        add_player_spawn(data, fixture.player);
        WorldlessSimulationTest harness{std::move(data).compile()};
        auto& simulation{harness.simulation()};
        simulation.start();
        if (yaw != 0.f) {
            // Bank through a diagonal heading on the firing tick.
            simulation.append_player_input({.yaw = yaw});
            advance_ticks(simulation, 44);
        }

        std::array const press{input};
        simulation.append_player_input({.events = press, .yaw = yaw});
        advance_ticks(simulation, 2);

        if (input == Input::FireSecondaryPressed) {
            EXPECT_EQ(simulation.missiles().size(), 1u);
        } else {
            EXPECT_EQ(simulation.lasers().get_number_spawned(),
                      mode == ShipLaserMode::Single ? 1u : 2u);
        }
        EXPECT_EQ(player_sim(simulation).health(simulation.entity_tables()).health,
                  fixture.player.health.health);
    }};

    fire(ShipLaserMode::Single, Input::FirePressed, 45.f);
    fire(ShipLaserMode::Double, Input::FirePressed, -90.f, 1.f);
    fire(ShipLaserMode::Hyper, Input::FirePressed, -90.f, 1.f);
    fire(ShipLaserMode::Single, Input::FireSecondaryPressed, 30.f);
}

TEST(PlayerFlight, MissileDetonatesOnCapitalShipDuringMultiTickAdvance) {
    auto data{make_data()};
    add_capital_spawn(data, {833, 0, 0}, Team::Red, 999.f);
    std::optional<ioj::sim::LevelResult> simulation_tick_zero_result;
    LevelSim simulation{
        std::move(data).compile(), *std::pmr::new_delete_resource(), simulation_tick_zero_result};
    simulation.start();
    constexpr std::array press{player::PlayerInputKind::FireSecondaryPressed};
    simulation.append_player_input({.events = press});
    advance_ticks(simulation, 1);
    auto const origin{simulation.entity_tables().locations(EntityType::PlayerShip)[0].x()};
    simulation.advance(2.1 * simulation.clock().tick_period());
    auto const& events{simulation.frame_events()};
    ASSERT_EQ(events.ticks.size(), 2U);
    EXPECT_EQ(events.ticks[0].explosions, 0U);
    EXPECT_EQ(events.ticks[1].explosions, 1U);
    ASSERT_EQ(events.explosions.size(), 1U);
    EXPECT_NEAR(events.explosions[0].location.x(), origin + 50000.f / 60.f, 0.01f);
}

TEST(PlayerFlight, MissileExpirySchedulesBlastWithoutContact) {
    auto data{make_data().compile()};
    data.missiles.lifetime = PositiveFinite<float>{0.01f};
    std::optional<ioj::sim::LevelResult> simulation_tick_zero_result;
    LevelSim simulation{
        std::move(data), *std::pmr::new_delete_resource(), simulation_tick_zero_result};
    simulation.start();
    constexpr std::array press{player::PlayerInputKind::FireSecondaryPressed};
    simulation.append_player_input({.events = press});
    advance_ticks(simulation, 1);
    auto const origin{simulation.entity_tables().locations(EntityType::PlayerShip)[0].x()};
    advance_ticks(simulation, 1);
    EXPECT_EQ(simulation.missiles().size(), 0U);
    EXPECT_TRUE(simulation.frame_events().explosions.empty());
    advance_ticks(simulation, 1);
    auto const& blasts{simulation.frame_events().explosions};
    ASSERT_EQ(blasts.size(), 1U);
    EXPECT_EQ(blasts.front().configuration, BlastKind::Missile);
    EXPECT_NEAR(blasts.front().location.x(), origin + 50000.f / 60.f, 0.01f);
}

TEST(PlayerFlight, SecondaryFireRequiresNewPressAfterCooldown) {
    std::optional<ioj::sim::LevelResult> simulation_tick_zero_result;
    LevelSim simulation{
        make_data().compile(), *std::pmr::new_delete_resource(), simulation_tick_zero_result};
    simulation.start();
    constexpr std::array press{player::PlayerInputKind::FireSecondaryPressed};
    simulation.append_player_input({.events = press});
    advance_ticks(simulation, 2);
    ASSERT_EQ(simulation.missiles().size(), 1U);
    auto const first{simulation.entity_tables().locations(EntityType::Missile)[0]};
    simulation.append_player_input({.events = press});
    advance_ticks(simulation, 58);
    ASSERT_EQ(simulation.missiles().size(), 1U);
    auto const second{simulation.entity_tables().locations(EntityType::Missile)[0]};
    EXPECT_NEAR(second.x() - first.x(), 50000.f * 58.f / 60.f, 1.f);
    EXPECT_FLOAT_EQ(first.y(), second.y());
    EXPECT_FLOAT_EQ(first.z(), second.z());
    simulation.append_player_input({.events = press});
    advance_ticks(simulation, 2);
    EXPECT_EQ(simulation.missiles().size(), 2U);
}

TEST(PlayerFlight, MissileDetonatesOnImpact) {
    auto data{make_data()};
    auto const contact{data.runtime.collision.overlap_response.damage_per_overlap_detection.get()};
    auto const blast{data.runtime.missiles.explosion.damage};
    add_capital_spawn(data,
                      {833, 0, 0},
                      Team::Blue,
                      999.f,
                      60.f,
                      settings::PositiveHealth::make(Health{contact + blast}));
    std::optional<ioj::sim::LevelResult> simulation_tick_zero_result;
    LevelSim simulation{
        std::move(data).compile(), *std::pmr::new_delete_resource(), simulation_tick_zero_result};
    auto const id{simulation.capital_ships().get_entities().entity_ids()[0]};
    auto const launcher{player_sim(simulation).entity_id()};
    simulation.start();
    constexpr std::array press{player::PlayerInputKind::FireSecondaryPressed};
    simulation.append_player_input({.events = press});
    advance_ticks(simulation, 2);
    EXPECT_EQ(simulation.missiles().size(), 0U);
    EXPECT_EQ(simulation.entity_tables().healths()[id], Health{blast});
    EXPECT_TRUE(simulation.frame_events().explosions.empty());

    advance_ticks(simulation, 1);
    auto const& events{simulation.frame_events()};
    ASSERT_EQ(events.explosions.size(), 1U);
    EXPECT_EQ(simulation.entity_tables().healths()[id], Health{0});
    EXPECT_EQ(simulation.entity_ledger().kills(launcher), 1U);
    ASSERT_EQ(events.deaths.size(), 1U);
    EXPECT_EQ(events.deaths.victims()[0], id);
    EXPECT_EQ(events.deaths.killers()[0], launcher);
}

TEST(PlayerFlight, QueuedTapProducesTransitionsOnOneTick) {
    std::optional<ioj::sim::LevelResult> simulation_tick_zero_result;
    LevelSim simulation{
        make_data().compile(), *std::pmr::new_delete_resource(), simulation_tick_zero_result};
    simulation.start();
    constexpr std::array commands{player::PlayerInputKind::BoostPressed,
                                  player::PlayerInputKind::BoostReleased,
                                  player::PlayerInputKind::FirePressed,
                                  player::PlayerInputKind::FireReleased};
    simulation.append_player_input({.events = commands});
    simulation.advance(0.0);
    auto const& events{simulation.frame_events().player};
    EXPECT_TRUE(events.empty());
    advance_ticks(simulation, 1);
    ASSERT_EQ(events.size(), 2u);
    EXPECT_EQ(player_sim(simulation).controller_state().effective_action,
              player::BoostBrakeState::None);
    simulation.advance(0.0);
    EXPECT_TRUE(events.empty());
}

TEST(PlayerFlight, LethalContactPublishesAtResolutionAndStoppedAdvanceClearsDeaths) {
    auto data{make_data()};
    auto const contact{data.runtime.collision.overlap_response.damage_per_overlap_detection.get()};
    data.runtime.player->config.cruise_speed = NonNegativeFinite<float>{0.f};
    data.runtime.player->health = ShipHealth{Health{contact}};
    add_capital_spawn(data, {}, Team::Blue, 999.f);

    std::optional<ioj::sim::LevelResult> simulation_tick_zero_result;
    LevelSim simulation{
        std::move(data).compile(), *std::pmr::new_delete_resource(), simulation_tick_zero_result};
    auto const& ship{player_sim(simulation)};
    auto const id{ship.entity_id()};

    auto const& events{simulation.frame_events()};
    simulation.advance(simulation.clock().tick_period());
    EXPECT_TRUE(ship.is_alive(simulation.entity_tables()));
    EXPECT_EQ(events.deaths.size(), 0u);

    simulation.start();
    simulation.advance(0.0);
    EXPECT_TRUE(ship.is_alive(simulation.entity_tables()));
    advance_ticks(simulation, 1);
    EXPECT_FALSE(ship.is_alive(simulation.entity_tables()));
    EXPECT_TRUE(simulation.entity_tables().ids(EntityType::PlayerShip).empty());
    EXPECT_EQ(simulation.entity_tables().ids(EntityType::CapitalShip).size(), 1U);
    ASSERT_EQ(events.deaths.size(), 1u);
    EXPECT_EQ(events.deaths.victims()[0], id);
    auto const& history{simulation.entity_ledger().history(id.entity_type())};
    EXPECT_EQ(history.death_ticks()[id.index()], events.base_tick);
    EXPECT_EQ(history.death_locations()[id.index()], events.deaths.locations()[0]);

    auto const* retired{simulation.player_ship_simulation()};
    ASSERT_NE(retired, nullptr);
    EXPECT_EQ(retired->entity_id(), id);

    bridge::LevelFrameStorage storage;
    EXPECT_FALSE(bridge::level_frame(simulation, storage).player);

    auto const result{simulation.stop_run(RunOutcome::make_quit())};
    ASSERT_TRUE(result);
    EXPECT_EQ(result->outcome, RunOutcome::make_quit());
    EXPECT_EQ(events.deaths.size(), 1u);
    simulation.advance(0.0);
    EXPECT_EQ(events.deaths.size(), 0u);

    EXPECT_FALSE(bridge::level_frame(simulation, storage).player);
}

TEST(PlayerFlight, HeldBoostStartsOnlyWhenBrakeReleases) {
    std::optional<ioj::sim::LevelResult> simulation_tick_zero_result;
    LevelSim simulation{
        make_data().compile(), *std::pmr::new_delete_resource(), simulation_tick_zero_result};
    simulation.start();
    auto const& events{simulation.frame_events().player};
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
    auto const orientation{[&simulation] {
        auto const orientations{simulation.entity_tables().orientations(EntityType::PlayerShip)};
        return orientations[0];
    }};
    simulation.append_player_input({.pitch = 0.25f, .yaw = 0.5f});
    advance_ticks(simulation, 30);
    auto const turn{to_rotator(orientation())};
    EXPECT_LT(turn.pitch, 0.f);
    EXPECT_GT(turn.yaw, 0.f);
    auto const current_velocity{velocity(simulation)};
    auto const forward{rotate_vector(orientation(), Vector3f{1.f, 0.f, 0.f})};
    EXPECT_NEAR(dot(current_velocity, forward), size(current_velocity), 0.01);

    constexpr std::array boost{player::PlayerInputKind::BoostPressed};
    simulation.append_player_input({.events = boost});
    advance_ticks(simulation, 120);
    EXPECT_NEAR(ship.energy(), 0.5f, 0.001f);

    advance_ticks(simulation, 120);
    EXPECT_NEAR(ship.energy(), 0.f, 0.005f);
    constexpr std::array release{player::PlayerInputKind::BoostReleased};
    simulation.append_player_input({.events = release});
    advance_ticks(simulation, 420);
    EXPECT_NEAR(ship.energy(), 1.f, 0.001f);
    EXPECT_NEAR(to_rotator(orientation()).roll, 0.0, 0.001);
}

}
