#include "support/simulation_checks.h"
#include "support/simulation_test_support.h"
#include <ioj/column_math.h>
#include <ioj/levels/collision_grid_geometry.h>
#include <ioj/sim/entities/entity_identity_layout.h>
#include <ioj/sim/player/player_input_kind.h>
#include <ioj/sim/tasks/instruction.h>
#include <ioj/sim/testing/entity_observations.h>

#include <array>
#include <memory_resource>
#include <optional>

namespace ioj::sim::tests::tick_phases {

static_assert(tasks::Instruction::storage.encoded_bits == 34);
static_assert(sizeof(tasks::Instruction) == 8);

auto make_world() -> SimulationScenario {
    SimulationScenario data{};
    data.runtime.clock_settings.tick_rate = ioj::Frequency::make(10.0);
    data.runtime.collision.grid_spec =
        collision::ValidCollisionGridSpec{{{16, 16, 4}, {1000.f, 1000.f, 1000.f}}};
    data.runtime.lasers.n_preallocated_instances = ::ioj::NonNegative<std::int32_t>::make(8);
    data.runtime.collision.overlap_response.damage_per_overlap_detection =
        ioj::Positive<std::int32_t>{25};

    for (auto const type : EnumTraits<EntityType>::values) {
        data.runtime.collision.entity_bounds.set_half_extents(type, {{10.f, 10.f, 10.f}});
    }

    return data;
}

void add_moving_player(SimulationScenario& data,
                       Vector3f const location = {},
                       float const cruise_speed = 0.f) {
    player::PlayerSpawnData spawn{};
    spawn.transform.location = location;
    spawn.config.cruise_speed = NonNegativeFinite<float>::make(cruise_speed);
    spawn.config.response_settling_time = PositiveFinite<float>{0.005f};
    if (cruise_speed > 0.f) {
        spawn.transform.rotation = to_quaternion(Rotator3d{0.0, 90.0, 0.0});
        spawn.middle_socket.rotation = to_quaternion(Rotator3d{0.0, -90.0, 0.0});
    }

    spawn.health = {Health{100}, Health{100}};
    spawn.team = Team::Green;

    add_player_spawn(data, spawn);
}

auto schedule_turret(SimulationScenario& data,
                     Vector3f const location,
                     SimTick const tick = SimTick{1}) -> std::uint32_t {
    auto const index{add_turret_spawn(data,
                                      location,
                                      {},
                                      Team::Green,
                                      settings::PositiveHealth{Health{100}},
                                      NonNegative<std::int32_t>{0})};
    data.entities[index].spawn_time_seconds = NonNegativeFinite<double>::make(
        static_cast<double>(tick.value()) / data.runtime.clock_settings.tick_rate.hz());
    return index;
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
        EXPECT_EQ(simulation.lasers().get_number_spawned(), shots);
        EXPECT_EQ(simulation.player_ship_simulation()->laser_firing_mode, LaserFiringState::idle);
        simulation.advance(1.0);
        EXPECT_EQ(simulation.lasers().get_number_spawned(), shots);

        simulation.append_player_input({.events = fire_input});
        simulation.advance(1.0);
        EXPECT_EQ(simulation.lasers().get_number_spawned(), shots * 2);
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
    EXPECT_GT(simulation.lasers().get_number_spawned(), 3u);
    EXPECT_EQ(simulation.player_ship_simulation()->laser_firing_mode, LaserFiringState::burst);

    constexpr std::array release_input{player::PlayerInputKind::FireReleased};
    simulation.append_player_input({.events = release_input});
    simulation.advance(1.0);
    auto const shots{simulation.lasers().get_number_spawned()};
    simulation.advance(1.0);
    EXPECT_EQ(simulation.lasers().get_number_spawned(), shots);
}

TEST(TickPhases, AuthoredSpawnOverlapsOnItsDispatchTick) {
    auto data{make_world()};
    add_capital_spawn(data,
                      {},
                      Team::White,
                      60.f,
                      60.f,
                      ioj::settings::PositiveHealth::make(ioj::sim::Health{100}));
    schedule_turret(data, {});

    std::optional<ioj::sim::LevelResult> simulation_tick_zero_result;
    LevelSim simulation{
        std::move(data).compile(), *std::pmr::new_delete_resource(), simulation_tick_zero_result};

    auto const clk_period{simulation.clock().tick_period()};

    auto const& ledger{simulation.entity_ledger()};

    EXPECT_EQ(ledger.count_alive(), 1);
    EXPECT_EQ(simulation.turrets().num_instances(), 0);

    simulation.start();
    simulation.advance(clk_period);
    EXPECT_EQ(simulation.turrets().num_instances(), 0);
    simulation.advance(clk_period);

    auto const view{simulation.read_access()};
    auto const& turrets{view.turrets().get_entities()};
    ASSERT_EQ(turrets.num(), 1);
    auto const turret{turrets.entity_ids()[0]};
    EXPECT_EQ(observe_entity(simulation, turret)->health.value(), 75);
    auto const capital_id{view.capitals().get_entities().entity_ids()[0]};
    EXPECT_EQ(simulation.entity_tables().healths()[team_agent_index(capital_id)].value(), 75);
    EXPECT_EQ(simulation.lasers().get_number_spawned(), 0);

    simulation.advance(clk_period);

    EXPECT_EQ(observe_entity(simulation, turret)->health.value(), 75);
    EXPECT_EQ(ledger.count_alive(), 2);
    EXPECT_EQ(simulation.turrets().num_instances(), 1);
}

TEST(TickPhases, CarrierSpawnIsDeferredAndClearsTheCarrier) {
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

    EXPECT_EQ(simulation.fighters().num_instances(), 0);
    simulation.advance(clk_period);

    auto const view{simulation.read_access()};
    auto const& fighters{view.fighters().entities()};
    ASSERT_EQ(fighters.num(), 1);
    auto const fighter{fighters.entity_ids()[0]};
    EXPECT_TRUE(entity_is_alive(simulation, fighter));
    EXPECT_EQ(observe_entity(simulation, fighter)->health.value(), 100);

    auto const parent{simulation.capital_ships().get_entities().entity_ids()[0]};
    EXPECT_EQ(observe_entity(simulation, parent)->health.value(), 100);
}

TEST(TickPhases, ThinkingFireIsDeferredWithActionMovementSnapshot) {
    auto data{make_world()};
    add_moving_player(data, {}, 1000.f);

    std::optional<ioj::sim::LevelResult> simulation_tick_zero_result;
    LevelSim simulation{
        std::move(data).compile(), *std::pmr::new_delete_resource(), simulation_tick_zero_result};

    auto const clk_period{simulation.clock().tick_period()};

    constexpr std::array fire_input{player::PlayerInputKind::FirePressed};
    simulation.append_player_input({.events = fire_input});

    auto const& player{*simulation.player_ship_simulation()};

    EXPECT_DOUBLE_EQ(player.physical_state().transform.location.y(), 0.0);
    EXPECT_EQ(simulation.lasers().num_instances(), 0);

    simulation.start();
    simulation.advance(clk_period);

    EXPECT_NEAR(player.physical_state().transform.location.y(), 100.0, 0.001);

    EXPECT_EQ(simulation.read_access().lasers().instances().num(), 0);
    simulation.advance(clk_period);

    auto const lasers{simulation.read_access().lasers().instances()};
    ASSERT_EQ(lasers.num(), 1);
    EXPECT_NEAR(lasers.locations().ys()[0], 200.f, 0.001f);
    EXPECT_NEAR(lasers.velocities().ys()[0], 1000.f, 0.002f);
}

TEST(TickPhases, ActionMovementIsVisibleToSameTickOverlapDetection) {
    auto data{make_world()};
    add_moving_player(data, {}, 1000.f);
    add_capital_spawn(data,
                      {{0.f, 100.f, 0.f}},
                      Team::White,
                      0.f,
                      60.f,
                      ioj::settings::PositiveHealth::make(ioj::sim::Health{100}));

    std::optional<ioj::sim::LevelResult> simulation_tick_zero_result;
    LevelSim simulation{
        std::move(data).compile(), *std::pmr::new_delete_resource(), simulation_tick_zero_result};

    auto const clk_period{simulation.clock().tick_period()};

    simulation.start();
    simulation.advance(clk_period);

    auto const* const player{simulation.player_ship_simulation()};
    EXPECT_NEAR(player->physical_state().transform.location.y(), 100.0, 0.001);
    EXPECT_EQ(player->health(simulation.entity_tables()).health.value(), 75);
}

TEST(TickPhases, DelayedEntityDeathTriggersAfterResolutionWithoutDuplicateOverlaps) {
    auto data{make_world()};
    data.runtime.collision.overlap_response.damage_per_overlap_detection =
        ioj::Positive<std::int32_t>{100};
    auto const capital_index{
        add_capital_spawn(data,
                          {},
                          Team::White,
                          60.f,
                          60.f,
                          ioj::settings::PositiveHealth::make(ioj::sim::Health{1000}))};
    auto const turret_index{schedule_turret(data, {})};
    data.logic.expressions = {
        data.logic.payloads.add(levels::EntityDestroyedExpr{data.entities[capital_index].id}),
        data.logic.payloads.add(levels::EntityDestroyedExpr{data.entities[turret_index].id}),
        data.logic.payloads.add(levels::AnyExpr{{0, 1}})};
    data.logic.rules = {{2, {data.logic.payloads.add(levels::WinEffect{Team::Green})}}};

    std::optional<ioj::sim::LevelResult> simulation_tick_zero_result;
    LevelSim simulation{
        std::move(data).compile(), *std::pmr::new_delete_resource(), simulation_tick_zero_result};

    auto const clk_period{simulation.clock().tick_period()};

    auto const& ledger{simulation.entity_ledger()};
    auto const& capitals{simulation.capital_ships()};

    simulation.start();
    simulation.advance(clk_period);
    EXPECT_EQ(simulation.read_access().frame_events().turret_changes.num(), 0u);
    auto const result{simulation.advance(clk_period)};

    EXPECT_EQ(simulation.turrets().num_instances(), 0);
    auto const& events{simulation.read_access().frame_events()};
    auto const changes{events.turret_changes.const_view()};
    ASSERT_EQ(changes.num(), 2);
    EXPECT_EQ(changes.kinds()[0], EntityFrameChangeKind::Spawn);
    EXPECT_EQ(changes.kinds()[1], EntityFrameChangeKind::Remove);
    EXPECT_EQ(changes.ids()[0], changes.ids()[1]);
    EXPECT_EQ(events.deaths.num(), 1);
    auto const dead_id{changes.ids()[1]};
    expect_entity_unregistered(simulation, dead_id);
    EXPECT_EQ(ledger.count_alive(), 1);
    auto const capital_id{capitals.get_entities().entity_ids()[0]};
    EXPECT_EQ(simulation.entity_tables().healths()[team_agent_index(capital_id)].value(), 900);
    ASSERT_TRUE(result);
    EXPECT_EQ(result->winner, Team::Green);

    EXPECT_FALSE(simulation.advance(clk_period));
    EXPECT_EQ(simulation.turrets().num_instances(), 0);
    expect_entity_unregistered(simulation, dead_id);
    EXPECT_EQ(simulation.state(), LevelState::Stopped);
}

TEST(TickPhases, AcceptedFireSurvivesShooterDeathAndDeathCannotBeHealed) {
    auto data{make_world()};
    add_moving_player(data);
    std::optional<ioj::sim::LevelResult> simulation_tick_zero_result;
    LevelSim simulation{
        std::move(data).compile(), *std::pmr::new_delete_resource(), simulation_tick_zero_result};

    auto const clk_period{simulation.clock().tick_period()};
    auto const* player{simulation.player_ship_simulation()};
    constexpr std::array fire_input{player::PlayerInputKind::FirePressed};
    simulation.append_player_input({.events = fire_input});
    simulation.add_player_health(Health{-100});
    simulation.start();
    simulation.advance(clk_period);
    EXPECT_TRUE(is_dead(player->health(simulation.entity_tables()).health));
    EXPECT_EQ(simulation.lasers().get_number_spawned(), 0);
    simulation.add_player_health(Health{100});
    EXPECT_TRUE(is_dead(player->health(simulation.entity_tables()).health));
    simulation.advance(clk_period);
    EXPECT_EQ(simulation.lasers().get_number_spawned(), 1);
    EXPECT_EQ(simulation.lasers().num_instances(), 1);
    EXPECT_FALSE(entity_is_alive(simulation, player->unique_entity_id));
    EXPECT_FALSE(observe_entity(simulation, player->unique_entity_id));
}

}
