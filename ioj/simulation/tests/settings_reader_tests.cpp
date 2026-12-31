#include "../../level_authoring/tests/module_fixture.h"
#include "../../level_authoring/tests/settings_diff.h"
#include <ioj/levels/authoring/definition_catalog.h>
#include <ioj/sim/levels/level_sim_init_data.h>
#include <ioj/sim/levels/level_simulation_builder.h>
#include <ioj/sim/levels/simulation_settings.h>
#include <ioj/testing/structural_diff.h>

#include <gtest/gtest.h>

#include <format>
#include <utility>

namespace ioj::sim::tests {
using ioj::testing::structurally_equal;
using levels::authoring::tests::load_settings;

TEST(SimulationSettingsReader, AppliesNestedOverridesIncludingExplicitDefaults) {
    auto expected{load_settings()};
    auto const source{
        ioj::levels::authoring::tests::read_test_settings(std::format(R"(
      (copy-with
        (copy-with base (:fighters (:speed 9000) (:laser (:damage 17) (:max-distance 50000)))
                  (:turrets (:laser (:damage 23))))
        (:fighters (:speed {}) (:laser (:damage 31)))))",
                                                                      expected.fighters.speed))};
    expected.fighters.laser.damage = 31;
    expected.fighters.laser.max_distance = ::ioj::PositiveFinite<float>::make(50000);
    expected.turrets.laser.damage = 23;
    EXPECT_PRED_FORMAT2(structurally_equal, expected, source);
    validate_settings(source);
}

TEST(SimulationSettingsReader, RejectsNegativeSpawnDelayBeforeSimulation) {
    auto const source{levels::authoring::tests::read_test_settings(
        "(copy-with base (:capital-ships (:spawn-delay -1)))")};

    EXPECT_DEATH(validate_settings(source), "nonnegative spawn delay");
}

TEST(SimulationSettingsReader, AppliesSharedCarrierAndTurretGeometry) {
    auto source{levels::authoring::tests::read_test_settings(R"(
      (copy-with base
        (:entity-definitions
          (:capital-ship (:launch-point-pattern "launch_point_%d"))
          (:turret (:fire-point #(20 0 30))))
        (:entity-geometry (:fighter-launch-points (list
          (fighter-launch-point :position #(100 200 300) :direction #(0 1 0)))))))")};
    validate_settings(source);
    LevelSimInitData data;
    apply_settings(source, data.collision.grid_spec, data);
    ASSERT_EQ(data.fighter_launch_points.size(), 1u);
    EXPECT_EQ(data.fighter_launch_points[0].direction, (Vector3f{0.f, 1.f, 0.f}));
    EXPECT_EQ(data.turret_fire_point_offset, (Vector3f{20.f, 0.f, 30.f}));
    EXPECT_EQ(data.column_launch_count, 0u);

    source.entity_geometry.fighter_launch_points.clear();
    EXPECT_DEATH(validate_settings(source), "requires fighter launch points");
    source.entity_definitions.capital_ship.launch_point_pattern.clear();
    validate_settings(source);
    apply_settings(source, data.collision.grid_spec, data);
    EXPECT_TRUE(data.fighter_launch_points.empty());
}

TEST(SimulationSettingsReader, InheritsAuthoredSettingsAndComposesLogic) {
    auto base{load_settings()};

    auto const level{ioj::levels::authoring::tests::read_test_level(R"(
      (level :id 'settings-logic :title "Settings and logic" :player 'player
        :entities (list (entity :id 'player :archetype 'player-fighter :team 'blue
                               :position #(0 0 0)))
        :settings (copy-with game-settings (:fighters (:laser (:damage 77))))
        :logic (logic
          (define delay (timer))
          (initially (start-timer delay 5))
          (on :when (timer-elapsed delay) :do (win 'blue)))))")};

    validate_settings(level.settings());
    auto& expected{base};
    auto const damage{expected.fighters.laser.damage};
    expected.fighters.laser.damage = 77;
    EXPECT_PRED_FORMAT2(structurally_equal, expected, level.settings());
    expected.fighters.laser.damage = damage;
    EXPECT_EQ(level.logic().timer_count, 1);
    EXPECT_EQ(level.logic().rules.size(), 1u);
    auto const inherited{ioj::levels::authoring::tests::read_test_level(R"(
          (level :id 'inherited :title "Inherited" :player 'player :settings game-settings
            :entities (list (entity :id 'player :archetype 'player-fighter :team 'blue
                                   :position #(0 0 0)))))")};
    EXPECT_PRED_FORMAT2(structurally_equal, base, inherited.settings());
    EXPECT_TRUE(inherited.logic().rules.empty());
    EXPECT_DEATH(static_cast<void>(ioj::levels::authoring::tests::read_test_settings(
                     "(copy-with base (:fighters (:laser (:damage 'invalid))))")),
                 "");
}

TEST(SimulationSettingsReader, ResolvesCollisionGridThroughOrdinaryLevelSettings) {
    auto base{load_settings()};
    base.fighters.speed = 7300.f;
    base.collision_grid.level_size = {80000.f, 60000.f, 40000.f};
    base.collision_grid.cell_size = {4000.f, 5000.f, 20000.f};
    base.collision_grid.damage_per_overlap_detection = ioj::Positive<std::int32_t>{75};
    auto const level{ioj::levels::authoring::tests::read_test_level(R"(
      (level :id 'grid :title "Grid" :player 'player
        :entities (list (entity :id 'player :archetype 'player-fighter :team 'blue
                               :position #(0 0 0)))
        :settings (copy-with
          (copy-with game-settings (:fighters (:speed 7300))
            (:collision-grid (:level-size #(80000 60000 40000))
                             (:damage-per-overlap-detection 75)))
          (:collision-grid (:cell-size #(4000 5000 20000))))))")};
    EXPECT_PRED_FORMAT2(structurally_equal, base, level.settings());
    validate_settings(level.settings());

    auto const grid{level.grid_spec().get()};
    EXPECT_EQ(grid.dimensions, (CellCoord{20, 12, 2}));
    EXPECT_EQ(grid.cell_dimensions, base.collision_grid.cell_size);
    auto const built{make_level_simulation_init_data(level, {}, {})};
    EXPECT_EQ(built.collision.grid_spec.get().dimensions, grid.dimensions);
    EXPECT_EQ(built.collision.grid_spec.get().cell_dimensions, grid.cell_dimensions);
}

TEST(SimulationSettingsReader, RejectsInvalidFieldsAndValues) {
    for (auto const expression :
         {"(copy-with base (:fighters (:fire-point-distance 1)))",
          "(copy-with base (:entity-limits (:fighters 100)))",
          "(copy-with base (:fighters (:speed 'fast)))",
          "(copy-with base (:fighters (:speed 1e100)))",
          "(copy-with base (:fighters (:health 1.5)))",
          "(copy-with base (:fighters (:health -1)))",
          "(copy-with base (:collision-grid (:damage-per-overlap-detection 0)))",
          "(copy-with base (:collision-grid (:damage-per-overlap-detection -1)))",
          "(copy-with base (:tick (:time-scale 0)))",
          "(copy-with base (:tick (:tick-rate 0)))",
          "(copy-with base (:tick (:tick-rate -1)))"}) {
        SCOPED_TRACE(expression);
        EXPECT_DEATH(
            validate_settings(ioj::levels::authoring::tests::read_test_settings(expression)), "");
    }
}
}
