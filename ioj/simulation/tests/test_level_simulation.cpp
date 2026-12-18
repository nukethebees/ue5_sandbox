#include "../../level_authoring/tests/module_fixture.h"
#include "support/simulation_test_support.h"
#include <ioj/levels/authoring/definition_reader.h>
#include <ioj/levels/collision_grid_geometry.h>
#include <ioj/sim/entities/entity_identity_layout.h>
#include <ioj/sim/levels/fighter_launch_column.h>
#include <ioj/sim/levels/level_result.h>
#include <ioj/sim/levels/level_simulation_builder.h>
#include <ioj/sim/testing/entity_observations.h>

#include <algorithm>
#include <array>
#include <memory_resource>
#include <optional>
#include <utility>

namespace ioj::sim::tests {

namespace {
auto make_battle_config() -> SimulationScenario {
    SimulationScenario data;
    data.runtime.collision.grid_spec =
        collision::ValidCollisionGridSpec{{{16, 16, 4}, {1000.f, 1000.f, 1000.f}}};
    data.runtime.lasers.n_preallocated_instances = ::ioj::NonNegative<std::int32_t>::make(16);
    for (auto const type : EnumTraits<EntityType>::values) {
        data.runtime.collision.entity_bounds.set_half_extents(type, {{10.f, 10.f, 10.f}});
    }

    return data;
}

auto make_battle() -> SimulationScenario {
    auto data{make_battle_config()};
    add_capital_spawn(data,
                      {{-1000.f, 0.f, 0.f}},
                      Team::Green,
                      60.f,
                      60.f,
                      ioj::settings::PositiveHealth::make(ioj::sim::Health{100}));
    add_capital_spawn(data,
                      {{1000.f, 0.f, 0.f}},
                      Team::White,
                      60.f,
                      60.f,
                      ioj::settings::PositiveHealth::make(ioj::sim::Health{100}));
    return data;
}

auto make_unspawned_battle() -> LevelSimInitData {
    auto data{make_battle()};
    data.logic.spawn_groups = {
        {.name = "first", .entities = {data.entities[0].id}},
        {.name = "second", .entities = {data.entities[1].id}},
    };
    return std::move(data).compile();
}

auto make_scheduled_battle() -> SimulationScenario {
    auto data{make_battle_config()};
    data.runtime.capital_ships.max_health = ::ioj::settings::PositiveHealth::make(Health{100});
    data.runtime.clock_settings.tick_rate = Frequency::make(10.0);
    auto definition{ioj::levels::authoring::tests::read_test_level(R"(
        (level :settings game-settings :id 'scheduled-battle :title "Scheduled Battle"
          :camera (camera :target-entity-ids '(hero) :offset-direction #(-1 0 0) :distance 1000)
          :entities (list
            (entity :id 'hero :archetype 'capital-ship :team 'blue :position #(-1000 0 0))
            (entity :id 'enemy :archetype 'capital-ship :team 'red :position #(1000 0 0)
              :spawn-time-seconds 0.21))))")};
    assert(definition);
    data.entities.assign(definition->entities().begin(), definition->entities().end());
    return data;
}

auto make_scheduled_acquisition_battle() -> SimulationScenario {
    auto data{make_scheduled_battle()};
    data.runtime.turrets.target_refresh_frequency = ::ioj::PositiveFinite<float>::make(10.f);
    // Keep the muzzle outside the turret's collision bounds so it cannot block its own query.
    data.runtime.turrets.fire_point_offset = Vector3f{20.f, 0.f, 0.f};
    add_turret_spawn(data,
                     {-1000.f, 1000.f, 0.f},
                     {},
                     Team::Blue,
                     settings::PositiveHealth{Health{100}},
                     NonNegative<std::int32_t>{0});
    return data;
}

}

/* **************************************** */
// Initialization and spatial queries
/* **************************************** */

TEST(IojSimulation, BuildsAndControlsAHeadlessPlayerFromNativeDefinitionAndGeometry) {
    auto settings{levels::authoring::tests::load_settings().value()};
    settings.tick.tick_rate = Frequency::make(30.);
    settings.fighters.speed = 1234.f;
    auto definition{levels::LevelDefinition::make(
        {.metadata = {.id = levels::LevelId{"headless-player"}, .title = "Headless player"},
         .player_entity_id = levels::EntityId{"player"},
         .entities = {{.id = levels::EntityId{"player"},
                       .archetype = levels::EntityArchetype::PlayerFighter,
                       .team = Team::Blue,
                       .position = {1200.0, 200.0, 0.0},
                       .health = settings::PositiveHealth{Health{275}}}},
         .settings = std::move(settings)})};
    ASSERT_TRUE(definition);
    auto const fixture{make_fixture()};
    LevelSimInitData geometry{make_simulation_data(fixture)};
    geometry.player = fixture.player;
    auto built{sim::make_level_simulation_init_data(*definition, std::move(geometry), {})};
    ASSERT_TRUE(built) << built.error().front();
    ASSERT_TRUE(built->player);
    EXPECT_EQ(built->player->transform.location, (Vector3f{1200.0, 200.0, 0.0}));
    EXPECT_EQ(built->player->team, Team::Blue);
    EXPECT_EQ(built->player->health.health, Health{275});
    EXPECT_EQ(built->player->left_socket, fixture.player.left_socket);
    EXPECT_EQ(built->player->right_socket, fixture.player.right_socket);
    EXPECT_EQ(built->player->body_transform, fixture.player.body_transform);
    EXPECT_EQ(built->fighters.speed, 1234.f);
    EXPECT_EQ(built->clock_settings.tick_rate.hz(), 30.0);
    EXPECT_EQ(built->level_metadata.id.value, "headless-player");

    std::optional<ioj::sim::LevelResult> simulation_tick_zero_result;
    LevelSim simulation{
        std::move(*built), *std::pmr::new_delete_resource(), simulation_tick_zero_result};

    auto const* player{simulation.player_ship_simulation()};
    ASSERT_NE(player, nullptr);
    simulation.start();
    simulation.advance(0.5);
    EXPECT_EQ(simulation.clock().get_completed_ticks().value(), 15);
    EXPECT_GT(player->physical_state().transform.location.x(), 1200.0);
    EXPECT_EQ(simulation.entity_ledger().count_alive(), 1);
}

TEST(IojSimulation, FighterAndTurretFireClearOfTheirLaunchers) {
    SimulationScenario data{make_fixture().data};
    data.entities.push_back({
        .id = levels::EntityId{"fighter"},
        .archetype = levels::EntityArchetype::Fighter,
        .team = Team::Blue,
        .position = {},
        .rotation = {0., 45., 0.},
    });
    auto const target{add_turret_spawn(data, {20000.f, 20000.f, 0.f}, {}, Team::Red)};
    data.logic.expressions = {
        data.logic.payloads.add(levels::EntityDestroyedExpr{data.entities[target].id})};
    data.logic.rules = {{0, {data.logic.payloads.add(levels::WinEffect{Team::Blue})}}};

    WorldlessSimulationTest harness{std::move(data).compile()};
    auto& simulation{harness.simulation()};
    simulation.start();
    auto const fighter{simulation.fighters().entities().entity_ids()[0]};
    auto const turret{simulation.turrets().get_entities().entity_ids()[0]};
    auto const fighter_health{observe_entity(simulation, fighter)->health};
    auto const turret_health{observe_entity(simulation, turret)->health};

    // Each launcher can fire once before its 330 ms cooldown expires.
    simulation.advance(0.3);
    EXPECT_EQ(simulation.lasers().get_number_spawned(), 2u);
    EXPECT_EQ(observe_entity(simulation, fighter)->health, fighter_health);
    EXPECT_EQ(observe_entity(simulation, turret)->health, turret_health);
}

TEST(IojSimulation, TiltedCarrierLaunchesInWorldZAboveItsCollisionBounds) {
    auto data{make_simulation_data(make_fixture())};
    auto& bounds{data.collision.entity_bounds};
    bounds.set_centre(EntityType::CapitalShip, {110.f, -30.f, 55.f});
    Vector3f const pivot{100.f, -900.f, 800.f};
    Rotator3f const rotation{25.f, 41.f, 15.f};
    auto const top{collision::make_entity_world_bounds(
                       bounds, EntityType::CapitalShip, pivot, to_quaternion(rotation))
                       .max.z()};
    auto const clearance{collision::get_entity_radius(bounds, EntityType::Fighter) +
                         data.fighters.avoidance_clearance_buffer};
    auto const column{fighter_launch_column(
        bounds, pivot, to_quaternion(rotation), data.fighters.avoidance_clearance_buffer)};
    EXPECT_EQ(column.first.x(), pivot.x());
    EXPECT_EQ(column.first.y(), pivot.y());
    EXPECT_GT(column.first.z() - clearance, top);
    EXPECT_GT(column.position(1).z() - column.first.z(), 2.f * clearance);
    auto const expected{forward_direction(Rotator3f{0.f, 131.f, 0.f})};
    EXPECT_NEAR(column.heading.x(), expected.x(), 1.e-6f);
    EXPECT_NEAR(column.heading.y(), expected.y(), 1.e-6f);
    EXPECT_EQ(column.heading.z(), 0.f);
}

TEST(IojSimulation, NativeStartupRejectsFutureSpawnsOutsideGrid) {
    auto definition{ioj::levels::authoring::tests::read_test_level(R"(
      (level :settings game-settings :id 'geometry :title "Geometry"
        :camera (camera :target-entity-ids '(capital) :offset-direction #(-1 0 0) :distance 1000)
        :entities (list (entity :id 'capital :archetype 'capital-ship :team 'blue
                               :position #(2000000 0 0) :spawn-time-seconds 5))))")};
    ASSERT_TRUE(definition);
    LevelSimInitData input{make_simulation_data(make_fixture())};
    auto built{sim::make_level_simulation_init_data(*definition, std::move(input), {})};
    ASSERT_FALSE(built);
    EXPECT_TRUE(std::ranges::any_of(built.error(), [](auto const& error) {
        return error.contains("outside the collision grid");
    }));
}

TEST(IojSimulation, ThinkingDiscoversScheduledSpawnOnFollowingTick) {
    auto data{make_scheduled_acquisition_battle()};
    std::optional<ioj::sim::LevelResult> simulation_tick_zero_result;
    LevelSim simulation{
        std::move(data).compile(), *std::pmr::new_delete_resource(), simulation_tick_zero_result};

    simulation.start();
    auto const dt{simulation.clock().tick_period()};
    simulation.advance(dt);
    simulation.advance(dt);
    EXPECT_TRUE(!simulation.turrets().get_entities().target_ids()[0].is_valid())
        << "Turret has no enemy before the scheduled spawn";
    simulation.advance(dt);
    EXPECT_EQ(simulation.capital_ships().num_instances(), 1);
    simulation.advance(dt);
    ASSERT_EQ(simulation.capital_ships().num_instances(), 2);
    EXPECT_FALSE(simulation.turrets().get_entities().target_ids()[0].is_valid());
    simulation.advance(dt);
    auto const target{simulation.turrets().get_entities().target_ids()[0]};
    ASSERT_TRUE(target.is_valid());
    EXPECT_EQ(simulation.entity_tables().teams()[team_agent_index(target)], Team::Red);
}

TEST(IojSimulation, LevelSimReturnsAllocationsToItsUpstream) {
    GameMemory upstream{*std::pmr::new_delete_resource()};

    {
        std::optional<ioj::sim::LevelResult> simulation_tick_zero_result;
        LevelSim simulation{make_battle().compile(), upstream, simulation_tick_zero_result};
    }

    EXPECT_EQ(upstream.stats().live_bytes, 0u);
}

TEST(IojSimulation, FirstDispatchedWinDeterminesResult) {
    auto data{make_battle()};
    data.logic.expressions = {data.logic.payloads.add(levels::AllExpr{})};
    data.logic.rules = {{0,
                         {data.logic.payloads.add(levels::WinEffect{Team::White}),
                          data.logic.payloads.add(levels::WinEffect{Team::Green}),
                          data.logic.payloads.add(levels::StopEffect{})}}};
    std::optional<ioj::sim::LevelResult> simulation_tick_zero_result;
    LevelSim simulation{
        std::move(data).compile(), *std::pmr::new_delete_resource(), simulation_tick_zero_result};

    simulation.start();
    auto const result{simulation.advance(1.0)};
    ASSERT_TRUE(result);
    EXPECT_EQ(result->winner, Team::White);
    EXPECT_EQ(result->tick, SimTick{1});
    EXPECT_EQ(result->reason, RunEndReason::LevelCompleted);
    simulation.advance(1.0);
    EXPECT_EQ(simulation.clock().get_completed_ticks(), SimTick{1});
}

TEST(IojSimulation, QuantizedTerminalEventsDispatchInFifoOrder) {
    auto data{make_scheduled_battle().compile()};
    auto& definitions{data.level_events};
    auto const second{definitions.add_stop_event(RunEndReason::WorldEnd)};
    auto const first{definitions.add_stop_event(RunEndReason::DurationReached)};
    EventHandle const pause{0, EventKind::Pause};
    std::array const events{pause, first, second, pause};
    add_timed_events(data, Duration::make(0.21), events);
    std::optional<ioj::sim::LevelResult> simulation_tick_zero_result;
    LevelSim simulation{
        std::move(data), *std::pmr::new_delete_resource(), simulation_tick_zero_result};

    simulation.start();
    simulation.advance(0.2);
    EXPECT_EQ(simulation.state(), LevelState::Running);
    EXPECT_EQ(simulation.clock().get_completed_ticks(), SimTick{2});

    auto const record{simulation.advance(0.225)};
    EXPECT_EQ(simulation.state(), LevelState::Stopped);
    EXPECT_EQ(simulation.clock().get_completed_ticks(), SimTick{3});
    EXPECT_EQ(simulation.capital_ships().num_instances(), 1);
    ASSERT_TRUE(record);
    EXPECT_FALSE(record->winner);
    EXPECT_EQ(record->reason, RunEndReason::DurationReached);
    EXPECT_EQ(record->tick, SimTick{3});

    EXPECT_FALSE(simulation.advance(1.0));
    EXPECT_FALSE(simulation.advance(0.0));
    EXPECT_EQ(simulation.state(), LevelState::Stopped);
    EXPECT_EQ(simulation.clock().get_completed_ticks(), SimTick{3});
    EXPECT_EQ(simulation.capital_ships().num_instances(), 1);
    EXPECT_FALSE(simulation.stop_run(RunEndReason::WorldEnd));
}

TEST(IojSimulation, PlayerlessVictoryStopsAtTheTimerDeadline) {
    auto data{make_scheduled_battle()};
    data.logic.timer_count = 1;
    data.logic.expressions = {data.logic.payloads.add(levels::TimerElapsedExpr{0})};
    data.logic.initial_effects = {
        data.logic.payloads.add(levels::StartTimerEffect{0, NonNegativeFinite<double>{0.2}})};
    data.logic.rules = {{0, {data.logic.payloads.add(levels::WinEffect{Team::Blue})}}};
    auto compiled{std::move(data).compile()};
    add_duration_limit(compiled, Duration::make(1.0));
    std::optional<ioj::sim::LevelResult> simulation_tick_zero_result;
    LevelSim simulation{
        std::move(compiled), *std::pmr::new_delete_resource(), simulation_tick_zero_result};

    simulation.start();
    auto const record{simulation.advance(1.0)};
    EXPECT_EQ(simulation.capital_ships().num_instances(), 1);
    ASSERT_TRUE(record);
    EXPECT_EQ(record->winner, Team::Blue);
    EXPECT_EQ(record->reason, RunEndReason::LevelCompleted);
    EXPECT_EQ(record->tick, SimTick{2});
}

TEST(IojSimulation, ZeroDurationStopsOnFirstTick) {
    auto data{make_battle_config().compile()};
    add_duration_limit(data, Duration::make(0));
    std::optional<ioj::sim::LevelResult> simulation_tick_zero_result;
    LevelSim simulation{
        std::move(data), *std::pmr::new_delete_resource(), simulation_tick_zero_result};

    simulation.start();
    simulation.advance(1.0);
    EXPECT_EQ(simulation.state(), LevelState::Stopped);
    EXPECT_EQ(simulation.clock().get_completed_ticks(), SimTick{1});
}

TEST(IojSimulation, InitialAndTriggeredTimersStopAtTheCombinedDeadline) {
    auto data{make_battle()};
    data.runtime.clock_settings.tick_rate = Frequency::make(10);
    auto& definitions{data.runtime.level_events};
    auto const first_timer{data.runtime.timers.add()};
    auto const second_timer{data.runtime.timers.add()};
    auto const first_elapsed{data.runtime.conditions.add_timer_elapsed(first_timer)};
    auto const second_elapsed{data.runtime.conditions.add_timer_elapsed(second_timer)};
    auto const initial_start{definitions.add_start_timer_event({first_timer, 2})};
    auto const later_start{definitions.add_start_timer_event({second_timer, 3})};
    definitions.enqueue(initial_start);
    definitions.add_trigger(first_elapsed, std::array{later_start});
    auto const stop{definitions.add_stop_event(RunEndReason::DurationReached)};
    definitions.add_trigger(second_elapsed, std::array{stop});

    std::optional<ioj::sim::LevelResult> simulation_tick_zero_result;
    LevelSim simulation{
        std::move(data).compile(), *std::pmr::new_delete_resource(), simulation_tick_zero_result};

    EXPECT_EQ(simulation.state(), LevelState::Paused);
    EXPECT_EQ(simulation.clock().get_completed_ticks(), SimTick{});
    EXPECT_EQ(simulation.conditions().result(first_elapsed), false);
    simulation.advance(10.0);
    EXPECT_EQ(simulation.clock().get_completed_ticks(), SimTick{});

    simulation.start();
    simulation.advance(0.1);
    simulation.advance(0.1);
    EXPECT_EQ(simulation.conditions().result(second_elapsed), false);
    simulation.advance(0.2);
    EXPECT_EQ(simulation.state(), LevelState::Running);
    simulation.advance(0.1);
    EXPECT_EQ(simulation.state(), LevelState::Stopped);
    EXPECT_EQ(simulation.clock().get_completed_ticks(), SimTick{5});
}

TEST(IojSimulation, InitialEventsSpawnAndStopAtTickZero) {
    auto data{make_unspawned_battle()};
    auto& definitions{data.level_events};
    auto const first_spawn{definitions.add_spawn_event({0, 1})};
    auto const second_spawn{definitions.add_spawn_event({1, 1})};
    auto const stop{definitions.add_stop_event(RunEndReason::WorldEnd)};
    for (auto const event : std::array{second_spawn, first_spawn, stop}) {
        definitions.enqueue(event);
    }

    std::optional<LevelResult> tick_zero_end_result;
    LevelSim simulation{std::move(data), *std::pmr::new_delete_resource(), tick_zero_end_result};

    EXPECT_EQ(simulation.state(), LevelState::Stopped);
    EXPECT_EQ(simulation.clock().get_completed_ticks(), SimTick{});
    EXPECT_EQ(simulation.capital_ships().num_instances(), 2);
    ASSERT_TRUE(tick_zero_end_result);
    EXPECT_EQ(tick_zero_end_result->reason, RunEndReason::WorldEnd);
    EXPECT_EQ(tick_zero_end_result->tick, SimTick{});
    EXPECT_FALSE(simulation.advance(1.0));
    EXPECT_EQ(simulation.clock().get_completed_ticks(), SimTick{});
}

TEST(IojSimulation, RunsWithoutACompletionOrDurationEvent) {
    auto data{make_battle_config()};
    data.runtime.clock_settings.tick_rate = Frequency::make(10);
    std::optional<ioj::sim::LevelResult> simulation_tick_zero_result;
    LevelSim simulation{
        std::move(data).compile(), *std::pmr::new_delete_resource(), simulation_tick_zero_result};

    simulation.start();
    simulation.advance(1.0);
    EXPECT_EQ(simulation.state(), LevelState::Running);
    EXPECT_EQ(simulation.clock().get_completed_ticks(), SimTick{10});
}

TEST(IojSimulation, QueuedPausePreservesPendingSpawnsUntilResume) {
    auto data{make_scheduled_battle().compile()};
    std::array const pause{EventHandle{0, EventKind::Pause}};
    add_timed_events(data, Duration::make(0.21), pause);
    std::optional<ioj::sim::LevelResult> simulation_tick_zero_result;
    LevelSim simulation{
        std::move(data), *std::pmr::new_delete_resource(), simulation_tick_zero_result};

    simulation.start();
    EXPECT_FALSE(simulation.advance(0.425));

    EXPECT_EQ(simulation.state(), LevelState::Paused);
    EXPECT_EQ(simulation.clock().phase(), SimulationPhase::BetweenTicks);
    EXPECT_EQ(simulation.clock().get_completed_ticks(), SimTick{3});
    EXPECT_EQ(simulation.capital_ships().num_instances(), 1);

    simulation.pause();
    simulation.pause();
    simulation.advance(1.0);
    EXPECT_EQ(simulation.clock().get_completed_ticks(), SimTick{3});
    simulation.start();
    simulation.advance(simulation.clock().tick_period());
    EXPECT_EQ(simulation.state(), LevelState::Running);
    EXPECT_EQ(simulation.clock().get_completed_ticks(), SimTick{5});
    EXPECT_EQ(simulation.capital_ships().num_instances(), 2);
    EXPECT_NEAR(simulation.read_access().interpolation_alpha(), 0.25, 1.e-9);

    simulation.pause();
    EXPECT_EQ(simulation.state(), LevelState::Running);
    EXPECT_FALSE(simulation.advance(0.0));
    EXPECT_EQ(simulation.state(), LevelState::Paused);
    EXPECT_EQ(simulation.clock().get_completed_ticks(), SimTick{5});

    auto const record{simulation.stop_run(RunEndReason::WorldEnd)};
    ASSERT_TRUE(record);
    EXPECT_EQ(record->reason, RunEndReason::WorldEnd);
    EXPECT_EQ(record->tick, SimTick{5});
}

TEST(IojSimulation, LevelSimCompiledInitialisationTest) {
    auto data{make_battle()};
    add_player_spawn(data, {});
    add_turret_spawn(data,
                     {{0.f, -1000.f, 0.f}},
                     {0.f, 90.f, 0.f},
                     Team::Green,
                     ioj::settings::PositiveHealth::make(ioj::sim::Health{20}),
                     ioj::NonNegative<std::int32_t>::make(5));
    add_turret_spawn(data,
                     {{0.f, 1000.f, 0.f}},
                     {},
                     Team::White,
                     ioj::settings::PositiveHealth::make(ioj::sim::Health{30}),
                     ioj::NonNegative<std::int32_t>::make(7));
    std::optional<ioj::sim::LevelResult> simulation_tick_zero_result;
    LevelSim simulation{
        std::move(data).compile(), *std::pmr::new_delete_resource(), simulation_tick_zero_result};

    EXPECT_EQ(simulation.clock().get_completed_ticks(), SimTick{});
    auto const* player{simulation.player_ship_simulation()};
    EXPECT_EQ(simulation.entity_ledger().count_alive(), 5)
        << "Every compiled initial entity is registered";
    auto const& health_table{simulation.entity_tables()};
    ASSERT_NE(player, nullptr);
    EXPECT_TRUE(player->is_alive(simulation.entity_tables()));
    auto const& turret_view{simulation.turrets()};
    auto const turrets{turret_view.get_entities()};
    auto const turret_count{turrets.num()};
    auto const rotations{health_table.orientations(EntityType::Turret).zs()};
    auto const turret_ids{turrets.entity_ids()};
    auto const teams{health_table.teams()};
    auto const healths{health_table.healths()};
    for (std::uint32_t i{}; i < turret_count; ++i) {
        auto const index{team_agent_index(turret_ids[i])};
        auto const rotated{teams[index] == Team::Green};
        EXPECT_EQ(healths[index].value(), rotated ? 20 : 30)
            << "Compiled turret health is retained";
        EXPECT_NEAR(rotations[i], rotated ? 0.70710678f : 0.f, 1.e-6f)
            << "Compiled turret rotation is retained";
    }

    EXPECT_EQ(turrets.num(), 2) << "Both compiled turrets are registered";
}

} // namespace tests
