#include "../../level_authoring/tests/module_fixture.h"
#include "support/simulation_test_support.h"
#include <ioj/levels/authoring/definition_reader.h>
#include <ioj/sim/entities/entity_ledger.h>
#include <ioj/sim/infrastructure/economy.h>
#include <ioj/sim/infrastructure/entities.h>
#include <ioj/sim/infrastructure/resource_building_mode.h>
#include <ioj/sim/infrastructure/resource_type.h>
#include <ioj/sim/levels/level_simulation_builder.h>
#include <ioj/sim/tasks/task_manager.h>
#include <ioj/sim/testing/level_sim_test_access.h>
#include <ioj/team_array.h>

#include <array>
#include <filesystem>
#include <format>
#include <memory_resource>

namespace ioj::sim::tests {
namespace {
auto level_reader() -> levels::authoring::DefinitionReader {
    return levels::authoring::DefinitionReader{std::filesystem::path{IOJ_PROJECT_SOURCE_DIR} /
                                               "LevelScripts"};
}

void expect_fighter_kill_from_objective(std::string_view const win_condition) {
    auto const definition{
        ioj::levels::authoring::tests::read_test_level(level_reader(),
                                                       std::format(R"(
      (level :id 'fighter-kill :title "Fighter kill"
        :relationships (team-relationships (enemies '(blue red)))
        :camera (camera :look-at '(blue-capital) :offset-direction '(-1 0 0) :distance 1000)
        :settings (settings
          :entity-geometry (module-ref (import-module "Settings/entity-geometry.scm") 'entity-geometry)
          :fighters (fighters
            :max-live-auto-spawned-fighters 2
            :laser (laser :damage 100 :projectile-speed 40000 :max-distance 40000)))
        :entities (list
          (entity :id 'blue-capital :archetype 'capital-ship :team 'blue
            :position '(-20000 0 0) :initial-spawn-delay 0 :spawn-cooldown 60)
          (entity :id 'red-capital :archetype 'capital-ship :team 'red
            :position '(20000 0 0) :health 30 :initial-spawn-delay 60 :spawn-cooldown 60))
        :logic (logic
          (define target-dead (entity-destroyed 'red-capital))
          (on :when {} :do (win 'blue)))))",
                                                                   win_condition))};
    ASSERT_TRUE(definition) << levels::format_diagnostics(definition.error());

    auto built{make_level_simulation_init_data(*definition, {}, {})};
    ASSERT_TRUE(built) << built.error().front();
    LevelSim simulation{std::move(*built), *std::pmr::new_delete_resource()};

    auto const capitals{simulation.capital_ships().get_entities()};
    ASSERT_EQ(capitals.num(), 2);
    auto const red{capitals.entity_ids()[1]};

    simulation.start();
    simulation.advance(10.0);

    auto const fighters{simulation.fighters().entities()};
    ASSERT_EQ(fighters.num(), 1);
    auto const fighter{fighters.entity_ids()[0]};
    auto const aim{Vector3d{fighters.view_aim_directions().resolve()[0]}};
    ASSERT_GT(size_squared(aim), 0.);
    auto const orientation{
        simulation.entity_tables().orientations.const_view<EntityType::Fighter>()[fighter]};
    EXPECT_NEAR(dot(rotate_vector(orientation, {1., 0., 0.}), normalized(aim)), 1., 0.0001);
    EXPECT_EQ(fighters.teams()[0], Team::Blue);
    auto const& ledger{simulation.entity_ledger()};
    EXPECT_EQ(ledger.issued_counts()[EntityType::Fighter], 1);
    EXPECT_EQ(ledger.history().life_state()[ledger.history_index(red)], LifeState::Combat);
    EXPECT_EQ(ledger.kills(fighters.entity_ids()[0]), 1u);
}
}

TEST(LevelAuthoringIntegration, BlueFighterDestroysRedCapitalFromWinObjective) {
    expect_fighter_kill_from_objective("target-dead");
}

TEST(LevelAuthoringIntegration, BigBattleSharesOneRoyalJellySourceBetweenFourFleets) {
    auto const path{std::filesystem::path{IOJ_PROJECT_SOURCE_DIR} /
                    "LevelScripts/big_battle/big_battle.scm"};
    auto const definition{level_reader().read_level_file(path)};
    ASSERT_TRUE(definition) << levels::format_diagnostics(definition.error());
    LevelRunTiming timing{};
    timing.time_scale = PositiveFinite<double>::make(1.);
    auto built{make_level_simulation_init_data(*definition, {}, timing)};
    ASSERT_TRUE(built) << built.error().front();
    LevelSim simulation{std::move(*built), *std::pmr::new_delete_resource()};
    simulation.start();

    simulation.advance(simulation.clock().tick_period());
    auto const& economy{simulation.read_access().economy()};
    auto const deposits{
        simulation.read_access().infrastructure().rows(EntityType::ResourceDeposit)};
    ASSERT_EQ(deposits.size(), 1u);
    EXPECT_EQ(deposits.front().resource_type, ResourceType::RoyalJelly);
    EXPECT_EQ(economy.deposit_stock(deposits.front().id), 1u);

    TeamArray<unsigned> consumers{};
    for (auto const& building :
         simulation.read_access().infrastructure().rows(EntityType::ResourceBuilding)) {
        if (building.resource_type == ResourceType::RoyalJelly &&
            building.resource_building_mode == ResourceBuildingMode::Consumer) {
            ++consumers[building.team];
        }
    }
    constexpr std::array teams{Team::Blue, Team::Red, Team::Green, Team::Magenta};
    for (auto team : teams) {
        EXPECT_EQ(consumers[team], 1u) << static_cast<int>(team);
    }
}

TEST(LevelAuthoringIntegration, RelayRaidBlueHaulerDeliversDefaultHoneyAfterRedRelayLoss) {
    auto const path{std::filesystem::path{IOJ_PROJECT_SOURCE_DIR} /
                    "LevelScripts/RelayRaid/RelayRaid.scm"};
    auto const definition{level_reader().read_level_file(path)};
    ASSERT_TRUE(definition) << levels::format_diagnostics(definition.error());
    for (auto id : {"blue-producer", "blue-consumer"}) {
        EXPECT_EQ(definition->entity(levels::EntityId{id}).resource_type, ResourceType::Honey);
    }

    LevelRunTiming timing{};
    timing.time_scale = PositiveFinite<double>::make(1.);
    auto built{make_level_simulation_init_data(*definition, {}, timing)};
    ASSERT_TRUE(built) << built.error().front();
    auto const tuning{built->economy};
    LevelSim simulation{std::move(*built), *std::pmr::new_delete_resource()};
    auto const authored_id = [&](char const* name) {
        auto const& entity{definition->entity(levels::EntityId{name})};
        auto const index{&entity - definition->entities().data()};
        return LevelSimTestAccess::level_entity_ids(simulation)[index];
    };
    auto const& economy{simulation.read_access().economy()};
    auto const battery{authored_id("red-battery")};
    auto const launcher{authored_id("red-launcher")};
    auto const factory{authored_id("red-factory")};
    ASSERT_TRUE(economy.powered(battery));
    ASSERT_TRUE(economy.powered(launcher));
    ASSERT_TRUE(economy.powered(factory));
    auto const relay{authored_id("red-relay")};
    LevelSimTestAccess::damage_queue(simulation)
        .add(relay, simulation.entity_tables().health.health(relay).value(), authored_id("pilot"));
    simulation.start();
    simulation.advance(2.);
    EXPECT_FALSE(economy.powered(battery));
    EXPECT_FALSE(economy.powered(launcher));
    EXPECT_TRUE(economy.powered(factory));
    EXPECT_EQ(simulation.task_manager().economic_stats()[Team::Blue].working_routes, 1u);
    EXPECT_EQ(simulation.points(Team::Blue), tuning.pickup_points);

    simulation.advance(5.);
    EXPECT_EQ(simulation.points(Team::Blue), tuning.pickup_points + tuning.delivery_points);
}

TEST(LevelAuthoringIntegration, BlueFighterAttacksTheValueOfALatchedWinCondition) {
    expect_fighter_kill_from_objective(R"(
        (latched-true (latch :when (any-of (entity-destroyed 'blue-capital) target-dead)
                             :value target-dead)))");
}

TEST(LevelAuthoringIntegration, ExplicitGroupsSpawnOnceAndPreserveDeathReferences) {
    auto const definition{ioj::levels::authoring::tests::read_test_level(level_reader(), R"(
      (level :id 'reserves :title "Reserves"
        :settings (settings :entity-geometry (module-ref (import-module "Settings/entity-geometry.scm") 'entity-geometry))
        :camera (camera :look-at '(hero) :offset-direction '(-1 0 0) :distance 1000)
        :entities (list
          (entity :id 'hero :archetype 'capital-ship :team 'blue :position '(-20000 0 0) :initial-spawn-delay 60)
          (entity :id 'reserve :archetype 'capital-ship :team 'red :position '(20000 0 0) :initial-spawn-delay 60)
          (entity :id 'turret :archetype 'static-turret :team 'red :position '(0 20000 0)))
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
    LevelSim simulation{std::move(*built), *std::pmr::new_delete_resource()};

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
    LevelSim second{std::move(*fresh), *std::pmr::new_delete_resource()};

    EXPECT_EQ(second.state(), LevelState::Paused);
    second.start();
    second.advance(2 * dt);
    EXPECT_EQ(second.capital_ships().num_instances(), 2);
    EXPECT_EQ(second.turrets().num_instances(), 1);
}

TEST(LevelAuthoringIntegration, SpawnEventsPreserveOverridesAndResolveDelayedEntityReferences) {
    auto definition{ioj::levels::authoring::tests::read_test_level(level_reader(), R"(
      (level :id 'authored-spawns :title "Authored spawns"
        :settings (module-ref (import-module "Settings/level-defaults.scm") 'game-settings)
        :camera (camera :look-at '(spinner) :offset-direction '(-1 0 0) :distance 1000)
        :entities (list
          (entity :id 'capital :archetype 'capital-ship :team 'blue
            :position '(-20000 0 0) :spawn-at 0.1 :health 345 :initial-spawn-delay 60 :spawn-cooldown 75)
          (entity :id 'spinner :archetype 'tube-spinner :team 'white
            :position '(0 30000 0) :rotation '(0 45 0) :initial-fire-point 1)
          (entity :id 'target :archetype 'static-turret :team 'red
            :position '(20000 0 0) :spawn-at 0.1 :health 234 :laser-damage 17)
          (entity :id 'wing :archetype 'fighter :team 'red :position '(0 -30000 0))
          (entity :id 'repair :archetype 'repair-craft :team 'blue :position '(45000 0 0)))
        :logic (logic
          (on :when (entity-destroyed 'target) :do (win 'blue)))))")};
    ASSERT_TRUE(definition) << levels::format_diagnostics(definition.error());

    auto built{make_level_simulation_init_data(*definition, {}, {})};
    ASSERT_TRUE(built) << built.error().front();
    auto const capital{built->level_events.capital_spawns().const_view()};
    auto const turret{built->level_events.turret_spawns().const_view()};
    auto const spinner{built->level_events.spinner_spawns().const_view()};
    ASSERT_EQ(capital.num(), 1);
    ASSERT_EQ(turret.num(), 1);
    ASSERT_EQ(spinner.num(), 1);
    EXPECT_EQ(capital.entity_indices()[0], LevelEntityRef{0});
    EXPECT_EQ(spinner.entity_indices()[0], LevelEntityRef{1});
    EXPECT_EQ(turret.entity_indices()[0], LevelEntityRef{2});
    EXPECT_FALSE(LevelEntityRef{}.is_valid());
    EXPECT_EQ(capital.healths()[0], Health{345});
    EXPECT_EQ(capital.initial_fighter_spawn_delays()[0], 60.f);
    EXPECT_EQ(capital.fighter_spawn_cooldowns()[0], 75.f);
    EXPECT_EQ(turret.healths()[0], Health{234});
    EXPECT_EQ(turret.laser_damages()[0], 17);
    EXPECT_EQ(spinner.initial_fire_point_indices()[0], 1);

    LevelSim simulation{std::move(*built), *std::pmr::new_delete_resource()};

    EXPECT_EQ(simulation.capital_ships().num_instances(), 0);
    auto const fighters{simulation.fighters().entities()};
    ASSERT_EQ(fighters.num(), 1u);
    EXPECT_EQ(fighters.teams()[0], Team::Red);
    ASSERT_EQ(simulation.spinners().num_instances(), 1);
    auto const spinner_id{simulation.spinners().get_entities().entity_ids()[0]};
    EXPECT_NEAR(to_rotator(simulation.entity_tables()
                               .orientations.const_view<EntityType::TubeSpinner>()[spinner_id])
                    .yaw,
                45.,
                0.0001);
    EXPECT_EQ(simulation.spinners().get_entities().next_fire_point_indices()[0], 1);
    EXPECT_EQ(simulation.turrets().num_instances(), 0);

    simulation.start();
    auto const dt{simulation.clock().tick_period()};
    EXPECT_FALSE(simulation.advance(dt));
    EXPECT_FALSE(simulation.advance(0.15));
    ASSERT_EQ(simulation.capital_ships().num_instances(), 1);
    ASSERT_EQ(simulation.turrets().num_instances(), 1);
    ASSERT_FALSE(simulation.advance(dt * tasks::TaskManager::allocation_period_ticks));

    auto const repair_ids{simulation.repair_craft().get_entities().entity_ids()};
    ASSERT_EQ(repair_ids.size(), 1u);
    auto const repair{repair_ids[0]};
    auto const& tables{simulation.entity_tables()};
    auto const heading{tables.orientations.const_view<EntityType::RepairCraft>()[repair]};
    auto const velocity{tables.velocities.const_view<EntityType::RepairCraft>()[repair]};
    ASSERT_LT(velocity.x(), 0.);
    EXPECT_NEAR(dot(rotate_vector(heading, {1., 0., 0.}), normalized(velocity)), 1., 0.0001);

    auto const victim{simulation.turrets().get_entities().entity_ids()[0]};
    auto const instigator{simulation.capital_ships().get_entities().entity_ids()[0]};
    auto& damage{LevelSimTestAccess::damage_queue(simulation)};
    damage.add(victim, 234, instigator);
    EXPECT_TRUE(simulation.advance(dt));
    EXPECT_EQ(simulation.turrets().num_instances(), 0);
    EXPECT_TRUE(simulation.entity_ledger().is_valid_unique_id(victim));
}
}
