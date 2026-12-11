#include <ioj/bridge/completed_level.h>
#include <ioj/constrained_numbers.h>
#include <ioj/constrained_strings.h>
#include <ioj/profiles/level_score.h>
#include <ioj/sim/levels/level_simulation_builder.h>
#include <ioj/sim/testing/level_sim_test_access.h>

#include <gtest/gtest.h>

#include <memory_resource>
#include <utility>

namespace ioj::profiles {
TEST(LevelScore, RequiresAPlayerAndAScorableEndReason) {
    CompletedLevel level{
        .metadata = {.id = levels::LevelId{"timed"}},
        .reason = sim::RunEndReason::DurationReached,
        .winner = {},
        .player_team = {},
        .outcome = LevelOutcome::Stopped,
        .elapsed_time = {},
        .player_team_kills = 0,
    };
    EXPECT_FALSE(make_level_score(level, 17));

    level.player_team = Team::Blue;
    EXPECT_TRUE(make_level_score(level, 17));

    level.reason = sim::RunEndReason::WorldEnd;
    EXPECT_FALSE(make_level_score(level, 17));

    level.reason = sim::RunEndReason::OrchestratorReset;
    EXPECT_FALSE(make_level_score(level, 17));
}

TEST(LevelScore, QueriesRetainedPlayerResultWithoutSideEffects) {
    levels::LogicDefinition logic;
    logic.timer_count = 1;
    logic.expressions = {logic.payloads.add(levels::TimerElapsedExpr{0})};
    logic.initial_effects = {
        logic.payloads.add(levels::StartTimerEffect{0, NonNegativeFinite<double>{0.2}})};
    logic.rules = {{0, {logic.payloads.add(levels::WinEffect{Team::Blue})}}};
    auto const definition{levels::LevelDefinition::make(
        {.metadata = {.id = levels::LevelId{"publication"},
                      .title = "Publication",
                      .par_time_seconds = 1.f},
         .player_entity_id = levels::EntityId{"player"},
         .logic = std::move(logic),
         .entities = {{.id = levels::EntityId{"player"},
                       .archetype = levels::EntityArchetype::PlayerFighter,
                       .team = Team::Blue,
                       .position = {0., 30000., 0.}},
                      {.id = levels::EntityId{"capital"},
                       .archetype = levels::EntityArchetype::CapitalShip,
                       .team = Team::Red},
                      {.id = levels::EntityId{"turret"},
                       .archetype = levels::EntityArchetype::StaticTurret,
                       .team = Team::Red,
                       .position = {20000., 0., 0.}}},
         .settings = {.entity_geometry = {.player_ship = {{}, {1.f, 1.f, 1.f}},
                                          .capital_ship = {{}, {1.f, 1.f, 1.f}},
                                          .fighter = {{}, {1.f, 1.f, 1.f}},
                                          .turret = {{}, {1.f, 1.f, 1.f}}}}})};
    ASSERT_TRUE(definition);
    auto built{sim::make_level_simulation_init_data(*definition, {}, {})};
    ASSERT_TRUE(built) << built.error().front();
    sim::LevelSim simulation{std::move(*built), *std::pmr::new_delete_resource()};
    EXPECT_EQ(simulation.state(), sim::LevelState::Paused);

    auto const player{simulation.player_ship_simulation()->unique_entity_id};
    auto& damage{sim::LevelSimTestAccess::damage_queue(simulation)};
    damage.add(simulation.capital_ships().get_entities().entity_ids()[0], 100000, player);
    damage.add(simulation.turrets().get_entities().entity_ids()[0], 100000, player);
    simulation.start();
    auto const result{simulation.advance(0.4)};
    ASSERT_TRUE(result);
    auto const completed{bridge::completed_level(simulation, *result)};
    auto const record{make_level_score(completed, 17)};
    ASSERT_TRUE(record);
    ScoreRecord const expected{.date = 17,
                               .level_name = NonEmptyString::make("publication"),
                               .team = Team::Blue,
                               .outcome = LevelOutcome::Victory,
                               .end_reason = sim::RunEndReason::LevelCompleted,
                               .kills = 2,
                               .time_seconds = NonNegativeFinite<float>{0.2f}};
    EXPECT_EQ(*record, expected);
    EXPECT_EQ(make_level_score(completed, 17), record);
    EXPECT_FALSE(simulation.stop_run(sim::RunEndReason::WorldEnd));
}
}
