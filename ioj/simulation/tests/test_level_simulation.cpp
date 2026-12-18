#include "../../level_authoring/tests/module_fixture.h"
#include "support/simulation_checks.h"
#include "support/simulation_test_support.h"
#include <ioj/column_math.h>
#include <ioj/levels/authoring/definition_reader.h>
#include <ioj/levels/collision_grid_geometry.h>
#include <ioj/sim/collision/world_aabbs.h>
#include <ioj/sim/entities/entity_identity_layout.h>
#include <ioj/sim/levels/fighter_launch_column.h>
#include <ioj/sim/levels/level_compilation.h>
#include <ioj/sim/levels/level_result.h>
#include <ioj/sim/levels/level_simulation_builder.h>
#include <ioj/sim/testing/entity_observations.h>
#include <ioj/sim/testing/laser_spawns.h>
#include <ioj/sim/testing/level_sim_test_access.h>

#include <algorithm>
#include <array>
#include <functional>
#include <memory_resource>
#include <optional>
#include <type_traits>
#include <utility>

namespace ioj::sim::tests {

static_assert(requires(LevelSim& simulation) {
    { simulation.lasers() } -> std::same_as<lasers::Sim const&>;
    { simulation.capital_ships() } -> std::same_as<capital_ships::Sim const&>;
    { simulation.fighters() } -> std::same_as<fighters::Sim const&>;
    { simulation.turrets() } -> std::same_as<turrets::Sim const&>;
    { simulation.entity_ledger() } -> std::same_as<EntityLedger const&>;
    { simulation.spatial_query_manager() } -> std::same_as<SpatialQueryManager const&>;
    { simulation.player_ship_simulation() } -> std::same_as<player::Sim const*>;
});

static_assert(
    std::is_const_v<std::remove_reference_t<
        decltype(std::declval<EntityTables const&>().locations(EntityType::Turret).xs()[0])>>);
static_assert(std::is_const_v<
              std::remove_reference_t<decltype(std::declval<EntityTables const&>().teams()[0])>>);
static_assert(std::is_const_v<std::remove_reference_t<
                  decltype(std::declval<SimulationFrameEvents const&>().turret_changes.ids()[0])>>);
static_assert(
    std::is_const_v<std::remove_reference_t<
        decltype(std::declval<lasers::Sim const&>().instances().lifetimes_remaining()[0])>>);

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
    data.runtime.tick_memory_capacity_bytes = 16 * 1024 * 1024;
    data.runtime.phase_memory_capacity_bytes = 16 * 1024 * 1024;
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

auto make_overlap_response_battle() -> SimulationScenario {
    auto data{make_battle()};
    data.runtime.collision.overlap_response.damage_per_overlap_detection =
        ioj::Positive<std::int32_t>{50};
    for (auto& entity : data.entities) {
        entity.health = settings::PositiveHealth{Health{5000}};
    }

    add_player_spawn(data, {});
    data.runtime.player->transform.location = {-1000.0, 0.0, 0.0};
    data.runtime.player->health = {Health{150}, Health{150}};
    data.runtime.collision.entity_bounds.set_half_extents(EntityType::CapitalShip,
                                                          {{100.f, 100.f, 100.f}});
    return data;
}

void kill_enemy(LevelSim& simulation) {
    auto& events{LevelSimTestAccess::damage_queue(simulation)};
    events.add(simulation.capital_ships().get_entities().entity_ids()[1],
               100,
               simulation.capital_ships().get_entities().entity_ids()[0]);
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

    std::optional<LevelResult> result;
    LevelSim simulation{std::move(data).compile(), *std::pmr::new_delete_resource(), result};
    simulation.start();
    auto const fighter{simulation.fighters().entities().entity_ids()[0]};
    auto const turret{simulation.turrets().get_entities().entity_ids()[0]};
    auto const fighter_health{observe_entity(simulation, fighter)->health};
    auto const turret_health{observe_entity(simulation, turret)->health};

    auto const period{simulation.clock().tick_period()};
    // Observe the first volley before either launcher can fire again.
    auto const& lasers{simulation.lasers()};
    for (int tick{}; tick < 18; ++tick) {
        simulation.advance(period);
        ASSERT_TRUE(simulation.read_access().frame_events().laser_impacts.is_empty());
        if (lasers.num_instances() == 2u) {
            break;
        }
    }

    auto const sources{lasers.instances().instigator_ids()};
    EXPECT_TRUE(std::ranges::contains(sources, fighter));
    EXPECT_TRUE(std::ranges::contains(sources, turret));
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
    EXPECT_EQ(simulation.turrets().get_entities().target_ids()[0],
              simulation.capital_ships().get_entities().entity_ids()[1]);
}

TEST(IojSimulation, QueryScratchMemoryIsReleasedAfterTheTick) {
    std::optional<ioj::sim::LevelResult> simulation_tick_zero_result;
    LevelSim simulation{make_scheduled_acquisition_battle().compile(),
                        *std::pmr::new_delete_resource(),
                        simulation_tick_zero_result};
    simulation.start();
    simulation.advance(simulation.clock().tick_period());
    auto const first_tick_frame_memory{simulation.memory_manager().phase_memory().stats()};
    EXPECT_EQ(first_tick_frame_memory.capacity_bytes, std::size_t{16 * 1024 * 1024})
        << "Frame memory uses the configured per-simulation capacity";
    EXPECT_EQ(first_tick_frame_memory.current_claimed_bytes, std::size_t{0})
        << "Frame memory is reset after the completed tick";
    EXPECT_TRUE(first_tick_frame_memory.last_frame_root_claim_count > 0)
        << "Turret scratch claimed frame memory during the tick";
    EXPECT_EQ(first_tick_frame_memory.outstanding_allocation_count, std::uint64_t{0})
        << "No turret scratch allocation survives the reset";
}

TEST(IojSimulation, LevelSimReturnsAllocationsToItsUpstream) {
    constexpr std::size_t frame_capacity{1024 * 1024};
    GameMemory upstream{*std::pmr::new_delete_resource()};
    auto data{make_battle()};
    data.runtime.tick_memory_capacity_bytes = frame_capacity;
    data.runtime.phase_memory_capacity_bytes = frame_capacity;

    {
        std::optional<ioj::sim::LevelResult> simulation_tick_zero_result;
        LevelSim simulation{std::move(data).compile(), upstream, simulation_tick_zero_result};
        auto const& memory{simulation.memory_manager()};
        auto const stats{memory.game_memory().stats()};
        EXPECT_GE(stats.live_allocation_count, 2u);
        EXPECT_GE(stats.live_bytes, 2 * frame_capacity);
        EXPECT_EQ(stats.live_bytes, upstream.stats().live_bytes);
        EXPECT_EQ(memory.phase_memory().stats().capacity_bytes, frame_capacity);
        EXPECT_EQ(memory.tick_memory().stats().capacity_bytes, frame_capacity);
    }

    EXPECT_EQ(upstream.stats().live_allocation_count, 0u);
    EXPECT_EQ(upstream.stats().live_bytes, 0u);
}

TEST(IojSimulation, PositionSamplesCanBecomeFalseWhileLatchRemembersArrival) {
    auto data{make_battle()};
    data.logic.expressions = {data.logic.payloads.add(levels::EntityReachedPositionExpr{
                                  data.entities[0].id,
                                  FiniteVector<float, 3>{Vector3f{-1000., 0., 0.}},
                                  NonNegativeFinite<double>{1.}}),
                              data.logic.payloads.add(levels::LatchedTrueExpr{0}),
                              data.logic.payloads.add(levels::NotExpr{{0}})};
    data.logic.latches = {{0, 0}};
    data.logic.rules = {{1, {data.logic.payloads.add(levels::WinEffect{Team::Blue})}},
                        {2, {data.logic.payloads.add(levels::StopEffect{})}}};
    auto compiled{std::move(data).compile()};
    auto const arrived{compiled.level_events.triggers()[0].condition};
    auto const gone{compiled.level_events.triggers()[1].condition};
    std::optional<ioj::sim::LevelResult> simulation_tick_zero_result;
    LevelSim simulation{
        std::move(compiled), *std::pmr::new_delete_resource(), simulation_tick_zero_result};

    simulation.start();
    auto const dt{simulation.clock().tick_period()};
    simulation.advance(dt);
    EXPECT_TRUE(simulation.events().pending_tick_end_events().empty());
    auto& damage{LevelSimTestAccess::damage_queue(simulation)};
    damage.add(simulation.capital_ships().get_entities().entity_ids()[0], 100, {});
    simulation.advance(dt);
    EXPECT_EQ(simulation.events().tick_end_events().size(), 2);
    EXPECT_TRUE(simulation.conditions().result(arrived));
    EXPECT_TRUE(simulation.conditions().result(gone));
}

TEST(IojSimulation, FirstDispatchedWinDeterminesResultAndStrandsOtherEffects) {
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
    EXPECT_EQ(simulation.events().tick_end_events().size(), 3);
    EXPECT_EQ(simulation.events().pending_tick_end_events().size(), 2);
    simulation.advance(1.0);
    EXPECT_EQ(simulation.clock().get_completed_ticks(), SimTick{1});
    EXPECT_EQ(simulation.events().tick_end_events().size(), 3);
}

TEST(IojSimulation, PreparationEventsSpawnInFifoOrderWithoutReplayingConsumedEvents) {
    auto data{make_unspawned_battle()};
    auto& definitions{data.level_events};
    auto const first{definitions.add_spawn_event({0, 1})};
    auto const second{definitions.add_spawn_event({1, 1})};
    std::array const events{second, first};
    add_timed_events(data, Duration::make(0), events);
    std::optional<ioj::sim::LevelResult> simulation_tick_zero_result;
    LevelSim simulation{
        std::move(data), *std::pmr::new_delete_resource(), simulation_tick_zero_result};

    simulation.start();
    auto const period{simulation.clock().tick_period()};

    simulation.advance(period);
    EXPECT_EQ(simulation.capital_ships().num_instances(), 0);
    EXPECT_TRUE(std::ranges::equal(simulation.events().pending_preparation_events(), events));
    simulation.advance(period);
    auto const& ledger{simulation.entity_ledger()};
    auto const capital_ids{simulation.capital_ships().get_entities().entity_ids()};
    auto const teams{simulation.entity_tables().teams()};
    ASSERT_EQ(capital_ids.size(), 2U);
    EXPECT_EQ(teams[team_agent_index(capital_ids[0])], Team::White);
    EXPECT_EQ(teams[team_agent_index(capital_ids[1])], Team::Green);
    EXPECT_TRUE(std::ranges::equal(simulation.events().preparation_events(), events));
    EXPECT_TRUE(simulation.events().pending_preparation_events().empty());
    simulation.advance(period);
    EXPECT_EQ(ledger.issued_counts()[EntityType::CapitalShip], 2);
}

TEST(IojSimulation, QuantizedTerminalEventsDispatchInFifoOrderAndRetainPendingEvents) {
    auto data{make_scheduled_battle().compile()};
    auto& definitions{data.level_events};
    auto const second{definitions.add_stop_event(RunEndReason::WorldEnd)};
    auto const first{definitions.add_stop_event(RunEndReason::DurationReached)};
    EventHandle const pause{0, EventKind::Pause};
    std::array const events{pause, first, second, pause};
    add_timed_events(data, Duration::make(0.21), events);
    auto const queued{definitions.tick_end_events()};
    std::vector<EventHandle> expected_history{queued.begin(), queued.end()};
    expected_history.append_range(events);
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
    EXPECT_TRUE(std::ranges::equal(simulation.events().tick_end_events(), expected_history));
    EXPECT_TRUE(std::ranges::equal(simulation.events().pending_tick_end_events(),
                                   std::array{second, pause}));
    ASSERT_EQ(simulation.events().pending_preparation_events().size(), 1);
    EXPECT_EQ(simulation.events().preparation_events().size(), 2);

    EXPECT_FALSE(simulation.advance(1.0));
    EXPECT_FALSE(simulation.advance(0.0));
    EXPECT_EQ(simulation.state(), LevelState::Stopped);
    EXPECT_EQ(simulation.clock().get_completed_ticks(), SimTick{3});
    EXPECT_EQ(simulation.capital_ships().num_instances(), 1);
    EXPECT_TRUE(std::ranges::equal(simulation.events().tick_end_events(), expected_history));
    EXPECT_TRUE(std::ranges::equal(simulation.events().pending_tick_end_events(),
                                   std::array{second, pause}));
    EXPECT_EQ(simulation.events().pending_preparation_events().size(), 1);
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

TEST(IojSimulation, InitialAndTriggeredTimerStartsUseDispatchWithoutAdvancingLogicDuringSetup) {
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
    EXPECT_TRUE(simulation.events().pending_tick_end_events().empty());
    simulation.advance(10.0);
    EXPECT_EQ(simulation.clock().get_completed_ticks(), SimTick{});

    simulation.start();
    simulation.advance(0.1);
    EXPECT_TRUE(
        std::ranges::equal(simulation.events().tick_end_events(), std::array{initial_start}));
    simulation.advance(0.1);
    EXPECT_TRUE(std::ranges::equal(simulation.events().tick_end_events(),
                                   std::array{initial_start, later_start}));
    EXPECT_EQ(simulation.conditions().result(second_elapsed), false);
    simulation.advance(0.2);
    EXPECT_EQ(simulation.state(), LevelState::Running);
    simulation.advance(0.1);
    EXPECT_EQ(simulation.state(), LevelState::Stopped);
    EXPECT_EQ(simulation.clock().get_completed_ticks(), SimTick{5});
    EXPECT_TRUE(std::ranges::equal(simulation.events().tick_end_events(),
                                   std::array{initial_start, later_start, stop}));
}

TEST(IojSimulation, InitialEventsPublishSpawnsAndRetainStrandedEventsAfterTerminalDispatch) {
    auto data{make_unspawned_battle()};
    auto& definitions{data.level_events};
    auto const first_spawn{definitions.add_spawn_event({0, 1})};
    auto const second_spawn{definitions.add_spawn_event({1, 1})};
    auto const start{definitions.add_start_timer_event({data.timers.add(), 1})};
    auto const stop{definitions.add_stop_event(RunEndReason::WorldEnd)};
    auto const stranded{definitions.add_start_timer_event({data.timers.add(), 1})};
    for (auto const event : std::array{second_spawn, first_spawn, start, stop, stranded}) {
        definitions.enqueue(event);
    }

    std::optional<LevelResult> tick_zero_end_result;
    LevelSim simulation{std::move(data), *std::pmr::new_delete_resource(), tick_zero_end_result};

    EXPECT_EQ(simulation.state(), LevelState::Stopped);
    EXPECT_EQ(simulation.clock().get_completed_ticks(), SimTick{});
    auto const capital_ids{simulation.capital_ships().get_entities().entity_ids()};
    auto const teams{simulation.entity_tables().teams()};
    ASSERT_EQ(capital_ids.size(), 2U);
    EXPECT_EQ(teams[team_agent_index(capital_ids[0])], Team::White);
    EXPECT_EQ(teams[team_agent_index(capital_ids[1])], Team::Green);
    EXPECT_TRUE(std::ranges::equal(simulation.events().preparation_events(),
                                   std::array{second_spawn, first_spawn}));
    EXPECT_TRUE(simulation.events().pending_preparation_events().empty());
    EXPECT_TRUE(std::ranges::equal(simulation.events().tick_end_events(),
                                   std::array{start, stop, stranded}));
    EXPECT_TRUE(
        std::ranges::equal(simulation.events().pending_tick_end_events(), std::array{stranded}));
    ASSERT_TRUE(tick_zero_end_result);
    EXPECT_EQ(tick_zero_end_result->reason, RunEndReason::WorldEnd);
    EXPECT_EQ(tick_zero_end_result->tick, SimTick{});
    EXPECT_FALSE(simulation.advance(1.0));
    EXPECT_EQ(simulation.clock().get_completed_ticks(), SimTick{});
    EXPECT_TRUE(
        std::ranges::equal(simulation.events().pending_tick_end_events(), std::array{stranded}));
}

TEST(IojSimulation, RuntimeDefinitionsAndTriggersExecuteInTheirExistingPhases) {
    auto data{make_unspawned_battle()};
    auto const timer{data.timers.add()};
    auto const elapsed{data.conditions.add_timer_elapsed(timer)};
    std::optional<ioj::sim::LevelResult> simulation_tick_zero_result;
    LevelSim simulation{
        std::move(data), *std::pmr::new_delete_resource(), simulation_tick_zero_result};
    auto& events{simulation.events()};
    auto const spawn{events.add_spawn_event({0, events.spawn_groups().num()})};
    auto const start{events.add_start_timer_event({timer, 2})};
    events.enqueue(spawn);
    events.enqueue(start);
    EXPECT_EQ(simulation.capital_ships().num_instances(), 0);
    simulation.start();
    auto const dt{simulation.clock().tick_period()};
    simulation.advance(dt);
    EXPECT_EQ(simulation.capital_ships().num_instances(), 2);
    EXPECT_FALSE(simulation.conditions().result(elapsed));

    auto const win{events.add_win_event(Team::Green)};
    EventHandle const pause{0, EventKind::Pause};
    events.add_trigger(elapsed, std::array{pause, win});
    EXPECT_EQ(simulation.state(), LevelState::Running);
    auto const result{simulation.advance(dt)};
    ASSERT_TRUE(result);
    EXPECT_EQ(result->winner, Team::Green);
    EXPECT_EQ(result->tick, SimTick{2});
    EXPECT_TRUE(std::ranges::equal(events.tick_end_events(), std::array{start, pause, win}));
}

TEST(IojSimulation, KillTaskValuesMergeByTeamAndTargetAcrossDiscoveryPasses) {
    auto data{make_battle()};
    data.entities[0].initial_spawn_delay = NonNegativeFinite<float>{0.f};
    data.runtime.column_launch_count = 1;
    data.runtime.fighters.speed = 0.f;
    data.logic.expressions = {
        data.logic.payloads.add(levels::EntityDestroyedExpr{data.entities[1].id}),
        data.logic.payloads.add(levels::AllExpr{{0, 0}})};
    data.logic.rules = {
        {0, {data.logic.payloads.add(levels::ChangePointsEffect{Team::Green, -10})}},
        {1, {data.logic.payloads.add(levels::ChangePointsEffect{Team::Blue, 5})}}};

    std::optional<ioj::sim::LevelResult> simulation_tick_zero_result;
    LevelSim simulation{
        std::move(data).compile(), *std::pmr::new_delete_resource(), simulation_tick_zero_result};
    auto& events{simulation.events()};
    auto const root{events.triggers().back().condition};
    auto const win{events.add_win_event(Team::Blue)};
    auto const bonus{events.add_change_points_event({Team::Green, 15})};
    auto const stop{events.add_stop_event(RunEndReason::WorldEnd)};
    events.add_trigger(root, std::array{win, bonus});
    events.add_trigger(root, std::array{win, win});
    events.add_trigger(root, std::array{stop, bonus});
    events.add_trigger(events.triggers().front().condition, std::array{win});

    simulation.start();
    auto const period{simulation.clock().tick_period()};
    simulation.advance(period);

    auto const& manager{simulation.task_manager()};
    constexpr tasks::TaskId green{1};
    constexpr tasks::TaskId blue{2};
    EXPECT_EQ(manager.task_value(green), -10);
    EXPECT_EQ(manager.task_value(blue), 3005);
    auto const target{simulation.capital_ships().get_entities().entity_ids()[1]};
    for (auto const task : {green, blue}) {
        EXPECT_EQ(manager.instruction(manager.first_instruction(task)).kill(), target);
    }

    auto const advance_to_next_allocation{[&] {
        for (std::uint32_t tick{}; tick < tasks::TaskManager::allocation_period_ticks; ++tick) {
            simulation.advance(period);
        }
    }};
    advance_to_next_allocation();
    auto const fighters{simulation.fighters().entities()};
    ASSERT_EQ(fighters.num(), 1);
    auto const index{fighters.entity_ids()[0].index()};
    auto const executors{simulation.entity_tables().executors().const_view<EntityType::Fighter>()};
    EXPECT_EQ(executors.current_instructions[index], tasks::TaskManager::idle_instruction);
    EXPECT_FALSE(executors.pending_tasks[index].is_valid());

    events.add_trigger(root, std::array{bonus, bonus});
    advance_to_next_allocation();
    EXPECT_EQ(manager.task_value(green), 20);
    EXPECT_EQ(manager.task_value(blue), 3005);
    EXPECT_EQ(executors.current_instructions[index], manager.first_instruction(green));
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
    EXPECT_EQ(simulation.events().preparation_events().size(), 2);
    EXPECT_TRUE(simulation.events().pending_preparation_events().empty());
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

TEST(IojSimulation, LaserFrameOutputsTest) {
    auto data{make_battle()};
    data.runtime.clock_settings.tick_rate = ioj::Frequency::make(10.0);
    std::optional<ioj::sim::LevelResult> simulation_tick_zero_result;
    LevelSim simulation{
        std::move(data).compile(), *std::pmr::new_delete_resource(), simulation_tick_zero_result};

    auto queue_shot = [](LevelSim& level, float const location) {
        lasers::LaserSpawnRequests requests;
        tests::add_laser_spawn(requests,
                               {{location, 0.f, 0.f}},
                               {},
                               {},
                               1,
                               2000.f,
                               10000.f,
                               level.capital_ships().get_entities().entity_ids()[0],
                               {Team::Green, EntityType::Fighter});
        LevelSimTestAccess::queue_laser_spawns(level, requests.const_view());
    };
    queue_shot(simulation, 700.f);
    queue_shot(simulation, 500.f);
    simulation.start();
    simulation.advance(0.425);
    auto const frame{simulation.read_access()};
    auto const& lasers{frame.lasers()};
    auto const& impacts{frame.frame_events().laser_impacts};
    auto const& ticks{frame.frame_events().ticks};
    EXPECT_EQ(lasers.num_instances(), 0) << "Impacted lasers leave authoritative storage";
    EXPECT_EQ(impacts.num(), 2) << "Both impacts survive the final empty fixed tick";
    ASSERT_EQ(ticks.size(), 4u);
    EXPECT_EQ(frame.frame_events().base_tick.value(), 0u);
    EXPECT_EQ(ticks[0].impacts, 0u);
    EXPECT_EQ(ticks[1].impacts, 1u);
    EXPECT_EQ(ticks[2].impacts, 2u);
    EXPECT_EQ(ticks[3].impacts, 2u);
    if (impacts.num() == 2) {
        EXPECT_TRUE((impacts.sources()[0] == LaserSource{Team::Green, EntityType::Fighter}))
            << "Neutral source is retained after removal";
    }

    simulation.advance(0.0);
    EXPECT_EQ(simulation.read_access().frame_events().laser_impacts.num(), 0)
        << "Next frame does not repeat consumed impacts";
}

TEST(IojSimulation, LevelSimCollisionBoundsTest) {
    auto data{make_battle()};
    std::array<WorldAABB, 1> static_bounds{
        WorldAABB{{{-10.f, 490.f, -10.f}}, {{10.f, 510.f, 10.f}}}};
    for (auto const& bounds : static_bounds) {
        data.runtime.collision.static_bounds.add(bounds.min, bounds.max);
    }

    std::optional<ioj::sim::LevelResult> simulation_tick_zero_result;
    LevelSim simulation{
        std::move(data).compile(), *std::pmr::new_delete_resource(), simulation_tick_zero_result};

    auto const clk_period{simulation.clock().tick_period()};

    auto const& queries{simulation.spatial_query_manager()};
    auto const initial_bounds{queries.entity_collision_bounds()};
    auto const initial_ids{initial_bounds.entity_ids()};
    EXPECT_NE(
        std::ranges::find(initial_ids, simulation.capital_ships().get_entities().entity_ids()[0]),
        initial_ids.end());
    EXPECT_EQ(queries.static_collision_bounds().num(), 1);

    simulation.start();
    simulation.advance(clk_period);
    auto const current_static_bounds{queries.static_collision_bounds()};
    ASSERT_EQ(current_static_bounds.num(), 1);
    EXPECT_EQ(current_static_bounds.min_points()[0].y(), 490.f);
    EXPECT_EQ(current_static_bounds.max_points()[0].y(), 510.f);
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
    auto compiled{std::move(data).compile()};
    auto const queued{compiled.level_events.preparation_events()};
    std::vector<EventHandle> const initial_events{queued.begin(), queued.end()};
    std::optional<ioj::sim::LevelResult> simulation_tick_zero_result;
    LevelSim simulation{
        std::move(compiled), *std::pmr::new_delete_resource(), simulation_tick_zero_result};

    EXPECT_EQ(simulation.clock().get_completed_ticks(), SimTick{});
    EXPECT_TRUE(simulation.events().pending_preparation_events().empty());
    EXPECT_TRUE(std::ranges::equal(simulation.events().preparation_events(), initial_events));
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

TEST(IojSimulation, PlayerPreservesPartialSpawnHealth) {
    auto data{make_battle_config()};
    add_player_spawn(data, {});
    data.runtime.player->health = {Health{50}, Health{100}};

    std::optional<ioj::sim::LevelResult> simulation_tick_zero_result;
    LevelSim simulation{
        std::move(data).compile(), *std::pmr::new_delete_resource(), simulation_tick_zero_result};

    auto const* const player{simulation.player_ship_simulation()};
    ASSERT_NE(player, nullptr);
    EXPECT_EQ(player->health(simulation.entity_tables()).health.value(), 50);
    EXPECT_EQ(player->health(simulation.entity_tables()).max_health.value(), 100);
}

TEST(IojSimulation, MixedWorldRemovalAndSubsequentSpawnPreserveHealthMappings) {
    auto data{make_battle()};
    player::PlayerSpawnData player_spawn{};
    player_spawn.health = {Health{100}, Health{100}};
    player_spawn.transform.location = {0.0, 5000.0, 0.0};
    add_player_spawn(data, player_spawn);
    add_turret_spawn(data,
                     {{0.f, 2000.f, 0.f}},
                     {},
                     Team::Green,
                     ioj::settings::PositiveHealth::make(ioj::sim::Health{100}),
                     ioj::NonNegative<std::int32_t>::make(0));
    add_turret_spawn(data,
                     {{0.f, 3000.f, 0.f}},
                     {},
                     Team::White,
                     ioj::settings::PositiveHealth::make(ioj::sim::Health{100}),
                     ioj::NonNegative<std::int32_t>::make(0));
    add_turret_spawn(data,
                     {{0.f, 4000.f, 0.f}},
                     {},
                     Team::Green,
                     ioj::settings::PositiveHealth::make(ioj::sim::Health{100}),
                     ioj::NonNegative<std::int32_t>::make(0));

    data.runtime.column_launch_count = 2;
    data.runtime.fighters.health = ::ioj::settings::PositiveHealth::make(Health{100});
    data.runtime.fighters.speed = 0.f;
    for (auto& entity : data.entities) {
        if (entity.archetype == levels::EntityArchetype::CapitalShip) {
            entity.initial_spawn_delay = NonNegativeFinite<float>{0.f};
        }
    }

    auto const scheduled{add_turret_spawn(data,
                                          {0.f, 6000.f, 0.f},
                                          {},
                                          Team::White,
                                          settings::PositiveHealth{Health{75}},
                                          NonNegative<std::int32_t>{0})};
    data.entities[scheduled].spawn_time_seconds =
        NonNegativeFinite<double>::make(4.0 / data.runtime.clock_settings.tick_rate.hz());

    std::optional<ioj::sim::LevelResult> simulation_tick_zero_result;
    LevelSim simulation{
        std::move(data).compile(), *std::pmr::new_delete_resource(), simulation_tick_zero_result};

    simulation.start();
    auto const tick_period{simulation.clock().tick_period()};
    simulation.advance(tick_period);
    simulation.advance(tick_period);

    auto const* const player{simulation.player_ship_simulation()};
    ASSERT_NE(player, nullptr);
    auto const surviving_capital{simulation.capital_ships().get_entities().entity_ids()[1]};
    std::int32_t fighter_count_before{};
    std::array<EntityId, 6> victims{};
    {
        auto const before{simulation.read_access()};
        auto const fighters{before.fighters().entities()};
        auto const turrets{before.turrets().get_entities()};
        ASSERT_GE(fighters.num(), 4);
        ASSERT_EQ(turrets.num(), 3);
        fighter_count_before = fighters.num();
        victims = {
            simulation.capital_ships().get_entities().entity_ids()[0],
            fighters.entity_ids()[0],
            fighters.entity_ids()[fighters.num() - 1],
            turrets.entity_ids()[0],
            turrets.entity_ids()[turrets.num() - 1],
            player->unique_entity_id,
        };
    }

    auto& damage{LevelSimTestAccess::damage_queue(simulation)};
    for (auto const victim : victims) {
        damage.add(victim, 10000, surviving_capital);
    }

    simulation.advance(tick_period);
    EXPECT_EQ(simulation.capital_ships().num_instances(), 1);
    EXPECT_EQ(simulation.fighters().num_instances(), fighter_count_before - 2);
    EXPECT_EQ(simulation.turrets().num_instances(), 1);
    EXPECT_TRUE(is_dead(player->health(simulation.entity_tables()).health));
    expect_entity_unregistered(simulation, player->unique_entity_id);

    simulation.advance(tick_period);
    EXPECT_EQ(simulation.turrets().num_instances(), 1);
    simulation.advance(tick_period);
    EXPECT_EQ(simulation.turrets().num_instances(), 2);
}

TEST(IojSimulation, LevelSimOverlapResponseTest) {
    std::optional<ioj::sim::LevelResult> simulation_tick_zero_result;
    LevelSim simulation{make_overlap_response_battle().compile(),
                        *std::pmr::new_delete_resource(),
                        simulation_tick_zero_result};

    simulation.start();
    auto const dt{simulation.clock().tick_period()};
    auto* player{simulation.player_ship_simulation()};
    ASSERT_NE(player, nullptr) << "The overlap fixture has a movable low-health entity";

    auto const player_id{player->unique_entity_id};
    auto const capital{simulation.capital_ships().get_entities().entity_ids()[0]};
    auto const& ledger{simulation.entity_ledger()};

    simulation.advance(dt);
    EXPECT_EQ(observe_entity(simulation, capital)->health.value(), 4950);
    EXPECT_EQ(observe_entity(simulation, player_id)->health.value(), 100);

    simulation.advance(2.0 * dt);
    EXPECT_FALSE(entity_is_alive(simulation, player_id))
        << "The low-health entity dies after three detected overlaps";
    EXPECT_EQ(observe_entity(simulation, capital)->health.value(), 4850)
        << "The capital receives one contribution per detected tick";
    EXPECT_TRUE(ledger.history().life_state()[ledger.history_index(player_id)] ==
                LifeState::Unknown)
        << "Overlap death uses the environmental death path";
    EXPECT_FALSE(tests::has_recorded_kills(ledger))
        << "Environmental overlap death gives no combat kill";
}

TEST(IojSimulation, SimulationsKeepClocksAndEntitiesIndependent) {
    std::optional<ioj::sim::LevelResult> first_tick_zero_result;
    LevelSim first{
        make_battle().compile(), *std::pmr::new_delete_resource(), first_tick_zero_result};
    std::optional<ioj::sim::LevelResult> second_tick_zero_result;
    LevelSim second{
        make_battle().compile(), *std::pmr::new_delete_resource(), second_tick_zero_result};

    first.start();
    second.start();
    auto const dt{first.clock().tick_period()};
    first.advance(dt);
    EXPECT_EQ(second.clock().get_completed_ticks(), SimTick{0});

    kill_enemy(first);
    first.advance(dt);
    second.advance(dt);
    EXPECT_EQ(first.capital_ships().num_instances(), 1);
    EXPECT_EQ(second.capital_ships().num_instances(), 2);
}

} // namespace tests
