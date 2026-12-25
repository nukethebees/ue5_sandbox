#include "../../level_authoring/tests/module_fixture.h"
#include "support/simulation_test_support.h"
#include <ioj/levels/authoring/definition_reader.h>
#include <ioj/rotator_math.h>
#include <ioj/sim/entities/entity_frame_changes.h>
#include <ioj/sim/entities/entity_tables.h>
#include <ioj/sim/levels/level_simulation_builder.h>

#include <format>
#include <memory_resource>
#include <optional>

namespace ioj::sim::tests {
namespace {
TEST(MineAuthoring, ExpandsFieldAndCapsAtCapacity) {
    auto const definition{levels::authoring::tests::read_test_level(R"(
      (level :id 'mines-test :title "Mines"
        :player 'pilot
        :entities (list (entity :id 'pilot :archetype 'player-fighter :team 'blue :position #(0 0 0)))
        :settings (copy-with game-settings (:entity-geometry
            (:mine (:centre #(0 0 0)) (:half-extents #(5 5 5)))))
        :mines (list (mine-placement :position #(5000 0 0)))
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
    auto const definition{
        ioj::levels::authoring::tests::read_test_level(std::format(R"(
      (level :id 'fighter-kill :title "Fighter kill"
        :camera (camera :target-entity-ids '(blue-capital) :offset-direction #(-1 0 0) :distance 1000)
        :settings (copy-with game-settings
          (:fighters (:max-live-auto-spawned-fighters 2)
            (:laser (:damage 100) (:projectile-speed 40000) (:max-distance 40000))))
        :entities (list
          (entity :id 'blue-capital :archetype 'capital-ship :team 'blue
            :position #(-20000 0 0) :initial-spawn-delay 0 :spawn-cooldown 60)
          (entity :id 'red-capital :archetype 'capital-ship :team 'red
            :position #(20000 0 0) :health 30 :initial-spawn-delay 60 :spawn-cooldown 60))
        :logic (logic
          (define target-dead (entity-destroyed 'red-capital))
          (on :when {} :do (win 'blue)))))",
                                                                   win_condition))};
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
    EXPECT_EQ(simulation.entity_tables().teams()[fighters.entity_ids()[0]], Team::Blue);
    auto const& ledger{simulation.entity_ledger()};
    EXPECT_EQ(ledger.issued_counts()[EntityType::Fighter], 1);
    EXPECT_EQ(ledger.life_state(red), LifeState::Combat);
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

TEST(LevelAuthoringIntegration, ExplicitGroupsSpawnOnce) {
    auto const definition{ioj::levels::authoring::tests::read_test_level(R"(
      (level :settings game-settings :id 'reserves :title "Reserves"
        :camera (camera :target-entity-ids '(hero) :offset-direction #(-1 0 0) :distance 1000)
        :entities (list
          (entity :id 'hero :archetype 'capital-ship :team 'blue :position #(-20000 0 0) :initial-spawn-delay 60)
          (entity :id 'reserve :archetype 'capital-ship :team 'red :position #(20000 0 0) :rotation #(0 90 0) :initial-spawn-delay 60)
          (entity :id 'turret :archetype 'static-turret :team 'red :position #(0 20000 0) :rotation #(0 -45 0)))
        :logic (logic
          (define group (spawn-group 'reserve '(reserve turret)))
          (define ready (timer))
          (initially (start-timer ready 0))
          (on :when (timer-elapsed ready) :do (list (spawn group) (spawn group))))))")};
    ASSERT_TRUE(definition) << levels::format_diagnostics(definition.error());
    auto built{make_level_simulation_init_data(*definition, {}, {})};
    ASSERT_TRUE(built);
    std::optional<ioj::sim::LevelResult> simulation_tick_zero_result;
    LevelSim simulation{
        std::move(*built), *std::pmr::new_delete_resource(), simulation_tick_zero_result};

    EXPECT_EQ(simulation.capital_ships().num_instances(), 1);
    EXPECT_EQ(simulation.turrets().num_instances(), 0);
    auto const& events{simulation.read_access().frame_events()};
    EXPECT_TRUE(events.ticks.empty());
    EXPECT_EQ(events.capital_changes.size(), 0U);
    EXPECT_EQ(events.turret_changes.size(), 0U);

    simulation.start();
    auto const dt{simulation.clock().tick_period()};
    simulation.advance(dt);
    EXPECT_EQ(simulation.capital_ships().num_instances(), 1);
    ASSERT_EQ(events.ticks.size(), 1U);
    EXPECT_EQ(events.ticks[0].capital_changes, 0U);
    EXPECT_EQ(events.ticks[0].turret_changes, 0U);

    simulation.advance(dt);
    ASSERT_EQ(simulation.capital_ships().num_instances(), 2);
    ASSERT_EQ(simulation.turrets().num_instances(), 1);
    ASSERT_EQ(events.ticks.size(), 1U);
    EXPECT_EQ(events.ticks[0].capital_changes, 1U);
    EXPECT_EQ(events.ticks[0].turret_changes, 1U);

    auto const expect_spawn{
        [](EntityFrameChanges const& changes, EntityId id, Vector3f location, float yaw) {
            ASSERT_EQ(changes.size(), 1U);
            EXPECT_EQ(changes.kinds()[0], EntityFrameChangeKind::Spawn);
            EXPECT_EQ(changes.ids()[0], id);
            EXPECT_EQ(changes.locations()[0], location);
            EXPECT_EQ(changes.rotations()[0], to_quaternion(Rotator3f{0.f, yaw, 0.f}));
            EXPECT_EQ(changes.teams()[0], Team::Red);
        }};
    auto const& tables{simulation.entity_tables()};
    expect_spawn(
        events.capital_changes, tables.ids(EntityType::CapitalShip)[1], {20000, 0, 0}, 90.f);
    expect_spawn(events.turret_changes, tables.ids(EntityType::Turret)[0], {0, 20000, 0}, -45.f);
}

TEST(LevelAuthoringIntegration, SpawnEventsPreserveOverrides) {
    auto definition{ioj::levels::authoring::tests::read_test_level(R"(
      (level :id 'authored-spawns :title "Authored spawns"
        :settings game-settings
        :camera (camera :target-entity-ids '(wing) :offset-direction #(-1 0 0) :distance 1000)
        :entities (list
          (entity :id 'capital :archetype 'capital-ship :team 'blue
            :position #(-20000 0 0) :spawn-time-seconds 0.1 :health 345 :initial-spawn-delay 60 :spawn-cooldown 75)
          (entity :id 'target :archetype 'static-turret :team 'red
            :position #(20000 0 0) :spawn-time-seconds 0.1 :health 234 :laser-damage 17)
          (entity :id 'wing :archetype 'fighter :team 'red :position #(0 -30000 0)))))")};
    ASSERT_TRUE(definition) << levels::format_diagnostics(definition.error());

    auto built{make_level_simulation_init_data(*definition, {}, {})};
    ASSERT_TRUE(built) << built.error().front();
    auto const capital{built->level_events.capital_spawns().const_view()};
    auto const turret{built->level_events.turret_spawns().const_view()};
    ASSERT_EQ(capital.num(), 1);
    ASSERT_EQ(turret.num(), 1);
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
    EXPECT_EQ(simulation.entity_tables().teams()[fighters.entity_ids()[0]], Team::Red);
    EXPECT_EQ(simulation.turrets().num_instances(), 0);

    simulation.start();
    auto const dt{simulation.clock().tick_period()};
    EXPECT_FALSE(simulation.advance(dt));
    EXPECT_FALSE(simulation.advance(0.15));
    ASSERT_EQ(simulation.capital_ships().num_instances(), 1);
    ASSERT_EQ(simulation.turrets().num_instances(), 1);
}
}
