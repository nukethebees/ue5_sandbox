#include "../../level_authoring/tests/module_fixture.h"
#include <ioj/sim/levels/level_sim_init_data.h>
#include <ioj/sim/levels/simulation_settings.h>

#include <gtest/gtest.h>

namespace ioj::sim::tests {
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
