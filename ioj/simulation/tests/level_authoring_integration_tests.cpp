#include "../../level_authoring/tests/module_fixture.h"
#include "support/simulation_test_support.h"
#include <ioj/levels/authoring/definition_reader.h>
#include <ioj/sim/entities/entity_identity_layout.h>
#include <ioj/sim/levels/level_simulation_builder.h>
#include <ioj/sim/testing/level_sim_test_access.h>

#include <filesystem>
#include <format>
#include <memory_resource>
#include <optional>

namespace ioj::sim::tests {
namespace {
auto level_reader() -> levels::authoring::DefinitionReader {
    return levels::authoring::DefinitionReader{std::filesystem::path{IOJ_PROJECT_SOURCE_DIR} /
                                               "LevelScripts"};
}

TEST(MineAuthoring, ExpandsFieldAndCapsAtCapacity) {
    auto const definition{levels::authoring::tests::read_test_level(level_reader(), R"(
      (level :id 'mines-test :title "Mines"
        :player 'pilot
        :entities (list (entity :id 'pilot :archetype 'player-fighter :team 'blue :position #(0 0 0)))
        :settings (settings :entity-geometry (entity-geometry
            :mine (mesh-bounds :centre #(0 0 0) :half-extents #(5 5 5))))
        :mines (list (mine :position #(5000 0 0)))
        :minefields (list
          (minefield :position #(10000 0 0) :shape 'box :half-extents #(16 5 5) :count 5)
          (minefield :position #(20000 0 0) :shape 'sphere :radius 50 :count 10))))")};
    ASSERT_TRUE(definition) << levels::format_diagnostics(definition.error());
    EXPECT_EQ(definition->minefields().size(), 2U);
    auto built{make_level_simulation_init_data(*definition, {}, {})};
    ASSERT_TRUE(built) << built.error().front();
    EXPECT_EQ(built->mine_positions.size(), 14U);
}

void expect_fighter_kill_from_objective(std::string_view const win_condition) {
    auto const definition{ioj::levels::authoring::tests::read_test_level(
        level_reader(),
        std::format(R"(
      (level :id 'fighter-kill :title "Fighter kill"
        :camera (camera :look-at '(blue-capital) :offset-direction #(-1 0 0) :distance 1000)
        :settings (settings
          :entity-geometry geometry
          :fighters (fighters
            :max-live-auto-spawned-fighters 2
            :laser (laser :damage 100 :projectile-speed 40000 :max-distance 40000)))
        :entities (list
          (entity :id 'blue-capital :archetype 'capital-ship :team 'blue
            :position #(-20000 0 0) :initial-spawn-delay 0 :spawn-cooldown 60)
          (entity :id 'red-capital :archetype 'capital-ship :team 'red
            :position #(20000 0 0) :health 30 :initial-spawn-delay 60 :spawn-cooldown 60))
        :logic (logic
          (define target-dead (entity-destroyed 'red-capital))
          (on :when {} :do (win 'blue)))))",
                    win_condition),
        R"((import "Settings/entity-geometry.scm" (entity-geometry geometry)))")};
    ASSERT_TRUE(definition) << levels::format_diagnostics(definition.error());

    auto built{make_level_simulation_init_data(*definition, {}, {})};
    ASSERT_TRUE(built) << built.error().front();
    std::optional<ioj::sim::LevelResult> simulation_tick_zero_result;
    LevelSim simulation{
        std::move(*built), *std::pmr::new_delete_resource(), simulation_tick_zero_result};

    auto const capitals{simulation.capital_ships().get_entities()};
    ASSERT_EQ(capitals.num(), 2);
    auto const red{capitals.entity_ids()[1]};

    simulation.start();
    simulation.advance(10.0);

    auto const fighters{simulation.fighters().entities()};
    ASSERT_EQ(fighters.num(), 1);
    EXPECT_EQ(simulation.entity_tables().teams()[team_agent_index(fighters.entity_ids()[0])],
              Team::Blue);
    auto const& ledger{simulation.entity_ledger()};
    EXPECT_EQ(ledger.issued_counts()[EntityType::Fighter], 1);
    EXPECT_EQ(ledger.history().life_state()[ledger.history_index(red)], LifeState::Combat);
    EXPECT_EQ(ledger.kills(fighters.entity_ids()[0]), 1u);
}
}

TEST(LevelAuthoringIntegration, BlueFighterDestroysRedCapitalFromWinObjective) {
    expect_fighter_kill_from_objective("target-dead");
}

TEST(LevelAuthoringIntegration, BlueFighterAttacksTheValueOfALatchedWinCondition) {
    expect_fighter_kill_from_objective(R"(
        (latched-true (latch :when (any-of (entity-destroyed 'blue-capital) target-dead)
                             :value target-dead)))");
}

TEST(LevelAuthoringIntegration, ExplicitGroupsSpawnOnceAndPreserveDeathReferences) {
    auto const definition{ioj::levels::authoring::tests::read_test_level(level_reader(), R"(
      (level :id 'reserves :title "Reserves"
        :camera (camera :look-at '(hero) :offset-direction #(-1 0 0) :distance 1000)
        :entities (list
          (entity :id 'hero :archetype 'capital-ship :team 'blue :position #(-20000 0 0) :initial-spawn-delay 60)
          (entity :id 'reserve :archetype 'capital-ship :team 'red :position #(20000 0 0) :initial-spawn-delay 60)
          (entity :id 'turret :archetype 'static-turret :team 'red :position #(0 20000 0)))
        :logic (logic
          (define group (spawn-group 'reserve '(reserve turret)))
          (define ready (timer))
          (define dead (all-of (entity-destroyed 'reserve) (entity-destroyed 'turret)))
          (define remembered (latch :when dead :value dead))
          (initially (start-timer ready 0))
          (on :when (timer-elapsed ready) :do (list (spawn group) (spawn group)))
          (on :when dead :do (spawn group))
          (on :when (latched-true remembered) :do (win 'blue)))))")};
    ASSERT_TRUE(definition) << levels::format_diagnostics(definition.error());
    auto build{[&] { return make_level_simulation_init_data(*definition, {}, {}); }};
    auto built{build()};
    ASSERT_TRUE(built);
    std::optional<ioj::sim::LevelResult> simulation_tick_zero_result;
    LevelSim simulation{
        std::move(*built), *std::pmr::new_delete_resource(), simulation_tick_zero_result};

    EXPECT_EQ(simulation.capital_ships().num_instances(), 1);
    EXPECT_EQ(simulation.turrets().num_instances(), 0);
    simulation.start();
    auto const dt{simulation.clock().tick_period()};
    simulation.advance(dt);
    EXPECT_EQ(simulation.capital_ships().num_instances(), 1);
    simulation.advance(dt);
    ASSERT_EQ(simulation.capital_ships().num_instances(), 2);
    ASSERT_EQ(simulation.turrets().num_instances(), 1);
    auto& damage{LevelSimTestAccess::damage_queue(simulation)};
    damage.add(simulation.capital_ships().get_entities().entity_ids()[1], 100000, {});
    damage.add(simulation.turrets().get_entities().entity_ids()[0], 100000, {});
    EXPECT_FALSE(simulation.advance(dt));
    auto const result{simulation.advance(dt)};
    ASSERT_TRUE(result);
    EXPECT_EQ(result->winner, Team::Blue);
    EXPECT_EQ(simulation.capital_ships().num_instances(), 1);
    EXPECT_EQ(simulation.turrets().num_instances(), 0);
    auto const& issued_counts{simulation.entity_ledger().issued_counts()};
    EXPECT_EQ(issued_counts[EntityType::CapitalShip], 2);
    EXPECT_EQ(issued_counts[EntityType::Turret], 1);

    auto fresh{build()};
    ASSERT_TRUE(fresh);
    std::optional<ioj::sim::LevelResult> second_tick_zero_result;
    LevelSim second{std::move(*fresh), *std::pmr::new_delete_resource(), second_tick_zero_result};

    EXPECT_EQ(second.state(), LevelState::Paused);
    second.start();
    second.advance(2 * dt);
    EXPECT_EQ(second.capital_ships().num_instances(), 2);
    EXPECT_EQ(second.turrets().num_instances(), 1);
}

TEST(LevelAuthoringIntegration, SpawnEventsPreserveOverridesAndResolveDelayedEntityReferences) {
    auto definition{ioj::levels::authoring::tests::read_test_level(
        level_reader(),
        R"(
      (level :id 'authored-spawns :title "Authored spawns"
        :settings game-settings
        :camera (camera :look-at '(wing) :offset-direction #(-1 0 0) :distance 1000)
        :entities (list
          (entity :id 'capital :archetype 'capital-ship :team 'blue
            :position #(-20000 0 0) :spawn-at 0.1 :health 345 :initial-spawn-delay 60 :spawn-cooldown 75)
          (entity :id 'target :archetype 'static-turret :team 'red
            :position #(20000 0 0) :spawn-at 0.1 :health 234 :laser-damage 17)
          (entity :id 'wing :archetype 'fighter :team 'red :position #(0 -30000 0)))
        :logic (logic
          (on :when (entity-destroyed 'target) :do (win 'blue)))))",
        R"((import "Settings/level-defaults.scm" game-settings))")};
    ASSERT_TRUE(definition) << levels::format_diagnostics(definition.error());

    auto built{make_level_simulation_init_data(*definition, {}, {})};
    ASSERT_TRUE(built) << built.error().front();
    auto const capital{built->level_events.capital_spawns().const_view()};
    auto const turret{built->level_events.turret_spawns().const_view()};
    ASSERT_EQ(capital.num(), 1);
    ASSERT_EQ(turret.num(), 1);
    EXPECT_EQ(capital.entity_indices()[0], LevelEntityRef{0});
    EXPECT_EQ(turret.entity_indices()[0], LevelEntityRef{1});
    EXPECT_FALSE(LevelEntityRef{}.is_valid());
    EXPECT_EQ(capital.healths()[0], Health{345});
    EXPECT_EQ(capital.initial_fighter_spawn_delays()[0], 60.f);
    EXPECT_EQ(capital.fighter_spawn_cooldowns()[0], 75.f);
    EXPECT_EQ(turret.healths()[0], Health{234});
    EXPECT_EQ(turret.laser_damages()[0], 17);

    std::optional<ioj::sim::LevelResult> simulation_tick_zero_result;
    LevelSim simulation{
        std::move(*built), *std::pmr::new_delete_resource(), simulation_tick_zero_result};

    EXPECT_EQ(simulation.capital_ships().num_instances(), 0);
    auto const fighters{simulation.fighters().entities()};
    ASSERT_EQ(fighters.num(), 1u);
    EXPECT_EQ(simulation.entity_tables().teams()[team_agent_index(fighters.entity_ids()[0])],
              Team::Red);
    EXPECT_EQ(simulation.turrets().num_instances(), 0);

    simulation.start();
    auto const dt{simulation.clock().tick_period()};
    EXPECT_FALSE(simulation.advance(dt));
    EXPECT_FALSE(simulation.advance(0.15));
    ASSERT_EQ(simulation.capital_ships().num_instances(), 1);
    ASSERT_EQ(simulation.turrets().num_instances(), 1);

    auto const victim{simulation.turrets().get_entities().entity_ids()[0]};
    auto const instigator{simulation.capital_ships().get_entities().entity_ids()[0]};
    auto& damage{LevelSimTestAccess::damage_queue(simulation)};
    damage.add(victim, 234, instigator);
    EXPECT_TRUE(simulation.advance(dt));
    EXPECT_EQ(simulation.turrets().num_instances(), 0);
    EXPECT_TRUE(simulation.entity_ledger().is_valid_unique_id(victim));
}
}
