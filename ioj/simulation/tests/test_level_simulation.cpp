#include "../../level_authoring/tests/module_fixture.h"
#include "support/simulation_test_support.h"
#include <ioj/bridge/level_score.h>
#include <ioj/duration.h>
#include <ioj/levels/authoring/definition_catalog.h>
#include <ioj/levels/collision_grid_geometry.h>
#include <ioj/levels/level_outcome.h>
#include <ioj/sim/entities/entity_tables.h>
#include <ioj/sim/levels/event_handle.h>
#include <ioj/sim/levels/fighter_launch_column.h>
#include <ioj/sim/levels/level_compilation.h>
#include <ioj/sim/levels/level_result.h>
#include <ioj/sim/levels/level_simulation_builder.h>
#include <ioj/sim/levels/run_outcome.h>
#include <ioj/sim/player/player_input_kind.h>
#include <ioj/sim/testing/entity_observations.h>

#include <algorithm>
#include <array>
#include <optional>
#include <utility>

namespace ioj::sim::tests {

namespace {
auto make_battle_config() -> SimulationScenario {
    SimulationScenario data;
    data.runtime.collision.grid_spec =
        ValidCollisionGridSpec{{{16, 16, 4}, {1000.f, 1000.f, 1000.f}}};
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
    data.logic.spawn_groups.emplace_back().name = "first";
    data.logic.spawn_groups[0].entities.push_back(data.entities[0].id);
    data.logic.spawn_groups.emplace_back().name = "second";
    data.logic.spawn_groups[1].entities.push_back(data.entities[1].id);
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
    data.entities.push_back(definition->entities());
    return data;
}

}

/* **************************************** */
// Initialization and spatial queries
/* **************************************** */

TEST(IojSimulation, BuildsAndControlsAHeadlessPlayerFromNativeDefinitionAndGeometry) {
    auto loaded_settings{levels::authoring::tests::load_settings()};
    ASSERT_TRUE(loaded_settings) << ioj::levels::format_diagnostics(loaded_settings.error());
    auto& settings{*loaded_settings};
    settings.tick.tick_rate = Frequency::make(30.);
    settings.fighters.speed = 1234.f;
    levels::LevelDefinitionComponents components{
        .metadata = {.id = levels::LevelId{"headless-player"}, .title = "Headless player"},
        .player_entity_id = levels::EntityId{"player"},
        .settings = std::move(settings)};
    components.entities.push_back({.id = levels::EntityId{"player"},
                                   .archetype = levels::EntityArchetype::PlayerFighter,
                                   .team = Team::Blue,
                                   .position = {1200.0, 200.0, 0.0},
                                   .health = settings::PositiveHealth{Health{275}}});
    auto definition{levels::LevelDefinition::make(std::move(components))};
    ASSERT_TRUE(definition);
    auto const fixture{make_fixture()};
    LevelSimInitData geometry{make_simulation_data(fixture)};
    geometry.player = fixture.player;
    auto built{sim::make_level_simulation_init_data(*definition, std::move(geometry), {})};
    ASSERT_TRUE(built) << built.error()[0];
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
    LevelSim simulation{std::move(*built), simulation_tick_zero_result};

    auto const* player{simulation.player_ship_simulation()};
    ASSERT_NE(player, nullptr);
    simulation.start();
    simulation.advance(0.5);
    EXPECT_EQ(simulation.clock().get_completed_ticks().value(), 15);
    EXPECT_GT(observe_entity(simulation, player->entity_id())->location.x(), 1200.0);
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
    data.logic.expressions.push_back(
        data.logic.payloads.add(levels::EntityDestroyedExpr{data.entities[target].id}));
    data.logic.rules.emplace_back().effects.push_back(
        data.logic.payloads.add(levels::WinEffect{Team::Blue}));

    WorldlessSimulationTest harness{std::move(data).compile()};
    auto& simulation{harness.simulation()};
    simulation.start();
    auto const fighter{simulation.fighters().entities().entity_ids()[0]};
    auto const turret{simulation.turrets().get_entities().entity_ids()[0]};
    auto const fighter_health{observe_entity(simulation, fighter)->health};
    auto const turret_health{observe_entity(simulation, turret)->health};

    // Each launcher can fire once before its 330 ms cooldown expires.
    simulation.advance(0.3);
    EXPECT_EQ(simulation.lasers().num_instances(), 2u);
    EXPECT_EQ(observe_entity(simulation, fighter)->health, fighter_health);
    EXPECT_EQ(observe_entity(simulation, turret)->health, turret_health);
}

TEST(IojSimulation, TiltedCarrierLaunchesInWorldZAboveItsCollisionBounds) {
    auto data{make_simulation_data(make_fixture())};
    auto& bounds{data.collision.entity_bounds};
    bounds.set_centre(EntityType::CapitalShip, {110.f, -30.f, 55.f});
    Vector3f const pivot{100.f, -900.f, 800.f};
    Rotator3f const rotation{25.f, 41.f, 15.f};
    auto const top{
        make_entity_world_bounds(bounds, EntityType::CapitalShip, pivot, to_quaternion(rotation))
            .max.z()};
    auto const clearance{get_entity_radius(bounds, EntityType::Fighter) +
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

TEST(LevelScore, ScoresOnlyCompletedRunsRelativeToThePlayerTeam) {
    auto const score_for = [](RunOutcome outcome) {
        auto data{make_battle_config()};
        data.runtime.clock_settings.tick_rate = Frequency::make(10);
        add_player_spawn(data, {.config = {}, .team = Team::Blue});
        WorldlessSimulationTest harness{std::move(data).compile()};
        auto& simulation{harness.simulation()};
        simulation.start();
        EXPECT_FALSE(simulation.advance(0.5));

        auto const result{simulation.stop_run(outcome)};
        return bridge::make_level_score(simulation, result.value());
    };

    EXPECT_FALSE(score_for(RunOutcome::make_quit()));

    auto const finished{score_for(RunOutcome::make_finished())};
    ASSERT_TRUE(finished);
    EXPECT_EQ(finished->outcome, LevelOutcome::Stopped);
    EXPECT_EQ(finished->team, Team::Blue);
    EXPECT_EQ(finished->level_name.ref(), "test-scenario");
    EXPECT_EQ(finished->time_seconds.get(), 0.5f);

    auto const victory{score_for(RunOutcome::make_won(Team::Blue))};
    ASSERT_TRUE(victory);
    EXPECT_EQ(victory->outcome, LevelOutcome::Victory);

    auto const defeat{score_for(RunOutcome::make_won(Team::Red))};
    ASSERT_TRUE(defeat);
    EXPECT_EQ(defeat->outcome, LevelOutcome::Defeat);
    EXPECT_EQ(defeat->team, Team::Blue);
}

TEST(IojSimulation, PlayerlessVictoryStopsAtTheTimerDeadline) {
    auto data{make_scheduled_battle()};
    data.logic.timer_count = 1;
    data.logic.expressions.push_back(data.logic.payloads.add(levels::TimerElapsedExpr{0}));
    data.logic.initial_effects.push_back(
        data.logic.payloads.add(levels::StartTimerEffect{0, NonNegativeFinite<double>{0.2}}));
    data.logic.rules.emplace_back().effects.push_back(
        data.logic.payloads.add(levels::WinEffect{Team::Blue}));
    auto compiled{std::move(data).compile()};
    std::optional<ioj::sim::LevelResult> simulation_tick_zero_result;
    LevelSim simulation{std::move(compiled), simulation_tick_zero_result};

    auto const ticks{
        levels::compile_timer_duration(Duration::make(1.0), simulation.clock().tick_rate())};
    ASSERT_TRUE(ticks);
    simulation.queue_level_end(*ticks);
    simulation.start();
    auto const record{simulation.advance(1.0)};
    EXPECT_EQ(simulation.capital_ships().num_instances(), 1);
    ASSERT_TRUE(record);
    EXPECT_EQ(record->outcome, RunOutcome::make_won(Team::Blue));
    EXPECT_EQ(record->tick, SimTick{2});
    EXPECT_FALSE(bridge::make_level_score(simulation, *record));
}

TEST(IojSimulation, ZeroDurationStopsOnFirstTick) {
    auto data{make_battle_config().compile()};
    std::optional<ioj::sim::LevelResult> simulation_tick_zero_result;
    LevelSim simulation{std::move(data), simulation_tick_zero_result};

    simulation.queue_level_end(0);
    simulation.start();
    auto const result{simulation.advance(1.0)};
    ASSERT_TRUE(result);
    EXPECT_EQ(result->outcome, RunOutcome::make_finished());
    EXPECT_EQ(result->tick, SimTick{1});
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
    auto const stop{EventHandle::make_stop_run(RunOutcome::make_finished())};
    definitions.add_trigger(second_elapsed, std::array{stop});

    std::optional<ioj::sim::LevelResult> simulation_tick_zero_result;
    LevelSim simulation{std::move(data).compile(), simulation_tick_zero_result};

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
    auto const result{simulation.advance(0.1)};
    ASSERT_TRUE(result);
    EXPECT_EQ(result->outcome, RunOutcome::make_finished());
    EXPECT_EQ(result->tick, SimTick{5});
    EXPECT_EQ(simulation.state(), LevelState::Stopped);
    EXPECT_EQ(simulation.clock().get_completed_ticks(), SimTick{5});
}

TEST(IojSimulation, InitialEventsSpawnAndStopAtTickZero) {
    auto data{make_unspawned_battle()};
    auto& definitions{data.level_events};
    auto const first_spawn{definitions.add_spawn_event({0, 1})};
    auto const second_spawn{definitions.add_spawn_event({1, 1})};
    auto const stop{EventHandle::make_stop_run(RunOutcome::make_quit())};
    for (auto const event : std::array{second_spawn, first_spawn, stop}) {
        definitions.enqueue(event);
    }

    std::optional<LevelResult> tick_zero_end_result;
    LevelSim simulation{std::move(data), tick_zero_end_result};

    EXPECT_EQ(simulation.state(), LevelState::Stopped);
    EXPECT_EQ(simulation.clock().get_completed_ticks(), SimTick{});
    EXPECT_EQ(simulation.capital_ships().num_instances(), 2);
    ASSERT_TRUE(tick_zero_end_result);
    EXPECT_EQ(tick_zero_end_result->outcome, RunOutcome::make_quit());
    EXPECT_EQ(tick_zero_end_result->tick, SimTick{});
    EXPECT_FALSE(simulation.advance(1.0));
    EXPECT_FALSE(simulation.stop_run(RunOutcome::make_finished()));
    EXPECT_EQ(simulation.clock().get_completed_ticks(), SimTick{});
}

TEST(IojSimulation, RunsWithoutACompletionOrDurationEvent) {
    auto data{make_battle_config()};
    data.runtime.clock_settings.tick_rate = Frequency::make(10);
    std::optional<ioj::sim::LevelResult> simulation_tick_zero_result;
    LevelSim simulation{std::move(data).compile(), simulation_tick_zero_result};

    EXPECT_EQ(simulation.player_ship_simulation(), nullptr);
    simulation.start();
    constexpr std::array input{player::PlayerInputKind::FirePressed};
    simulation.append_player_input({.events = input});
    simulation.advance(1.0);

    EXPECT_EQ(simulation.player_ship_simulation(), nullptr);
    EXPECT_TRUE(simulation.entity_tables().ids(EntityType::PlayerShip).empty());
    EXPECT_EQ(simulation.state(), LevelState::Running);
    EXPECT_EQ(simulation.clock().get_completed_ticks(), SimTick{10});
}

TEST(IojSimulation, QueuedPausePreservesPendingSpawnsUntilResume) {
    auto data{make_scheduled_battle().compile()};
    std::array const pause{EventHandle::make_pause()};
    add_timed_events(data, Duration::make(0.21), pause);
    std::optional<ioj::sim::LevelResult> simulation_tick_zero_result;
    LevelSim simulation{std::move(data), simulation_tick_zero_result};

    simulation.start();
    EXPECT_FALSE(simulation.advance(0.425));

    EXPECT_EQ(simulation.state(), LevelState::Paused);
    EXPECT_EQ(simulation.clock().get_completed_ticks(), SimTick{3});

    simulation.pause();
    simulation.pause();
    simulation.advance(1.0);
    EXPECT_EQ(simulation.clock().get_completed_ticks(), SimTick{3});
    simulation.start();
    simulation.advance(simulation.clock().tick_period());
    EXPECT_EQ(simulation.state(), LevelState::Running);
    EXPECT_EQ(simulation.clock().get_completed_ticks(), SimTick{5});
    EXPECT_EQ(simulation.capital_ships().num_instances(), 2);
    EXPECT_NEAR(simulation.clock().interpolation_alpha(), 0.25, 1.e-9);

    simulation.pause();
    EXPECT_EQ(simulation.state(), LevelState::Running);
    EXPECT_FALSE(simulation.advance(0.0));
    EXPECT_EQ(simulation.state(), LevelState::Paused);
    EXPECT_EQ(simulation.clock().get_completed_ticks(), SimTick{5});

    auto const record{simulation.stop_run(RunOutcome::make_quit())};
    ASSERT_TRUE(record);
    EXPECT_EQ(record->outcome, RunOutcome::make_quit());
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
    LevelSim simulation{std::move(data).compile(), simulation_tick_zero_result};

    EXPECT_EQ(simulation.clock().get_completed_ticks(), SimTick{});
    auto const* player{simulation.player_ship_simulation()};
    EXPECT_EQ(simulation.entity_ledger().count_alive(), 5)
        << "Every compiled initial entity is registered";
    auto const& health_table{simulation.entity_tables()};
    ASSERT_NE(player, nullptr);
    EXPECT_TRUE(player->is_alive(simulation.entity_tables()));
    auto const& turret_view{simulation.turrets()};
    auto const& turrets{turret_view.get_entities()};
    auto const turret_count{turrets.size()};
    auto const rotations{health_table.orientations(EntityType::Turret).zs()};
    auto const turret_ids{turrets.entity_ids()};
    auto const teams{health_table.teams().values(EntityType::Turret)};
    auto const healths{health_table.healths().values(EntityType::Turret)};
    for (std::uint32_t i{}; i < turret_count; ++i) {
        auto const id{turret_ids[i]};
        auto const rotated{teams[id.index()] == Team::Green};
        EXPECT_EQ(healths[id.index()].value(), rotated ? 20 : 30)
            << "Compiled turret health is retained";
        EXPECT_NEAR(rotations[i], rotated ? 0.70710678f : 0.f, 1.e-6f)
            << "Compiled turret rotation is retained";
    }

    EXPECT_EQ(turrets.size(), 2) << "Both compiled turrets are registered";
}

} // namespace tests
