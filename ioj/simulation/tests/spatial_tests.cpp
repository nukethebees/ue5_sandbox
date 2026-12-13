#include "ioj/sim/collision/collision_grid.h"

#include <gtest/gtest.h>

#include <limits>

namespace ioj::sim::tests {

TEST(CollisionGrid, ValidatesDimensionsCellSizeAndCellCount) {
    EXPECT_TRUE(collision::is_configured({{2, 3, 4}, Vector3f{{5000.0f, 5000.0f, 20000.0f}}}));
    EXPECT_FALSE(collision::is_configured({{0, 3, 4}, Vector3f{{5000.0f, 5000.0f, 20000.0f}}}));
    EXPECT_FALSE(collision::is_configured({{-1, 3, 4}, Vector3f{{5000.0f, 5000.0f, 20000.0f}}}));
    EXPECT_FALSE(collision::is_configured({{2, 3, 4}, Vector3f{{5000.0f, 0.0f, 20000.0f}}}));
    EXPECT_FALSE(collision::is_configured({{2, 3, 4}, Vector3f{{5000.0f, -1.0f, 20000.0f}}}));
    EXPECT_FALSE(collision::is_configured(
        {{2, 3, 4}, Vector3f{{std::numeric_limits<float>::quiet_NaN(), 1.0f, 1.0f}}}));
    EXPECT_FALSE(collision::is_configured(
        {{2, 3, 4}, Vector3f{{std::numeric_limits<float>::infinity(), 1.0f, 1.0f}}}));
    EXPECT_FALSE(collision::is_configured(
        {{2, 3, 4}, Vector3f{{-std::numeric_limits<float>::infinity(), 1.0f, 1.0f}}}));
    EXPECT_FALSE(collision::is_configured(
        {{std::numeric_limits<int>::max(), 2, 1}, Vector3f{{1.0f, 1.0f, 1.0f}}}));
}

TEST(CollisionGrid, CalculatesDimensionsFromWorldAndCellSizes) {
    EXPECT_EQ(collision::calculate_grid_dimensions(Vector3f{{2000000.0f, 2000000.0f, 100000.0f}},
                                                   Vector3f{{5000.0f, 5000.0f, 20000.0f}}),
              (collision::CellCoord{400, 400, 5}));
    EXPECT_EQ(collision::calculate_grid_dimensions(Vector3f{{10.1f, 20.0f, 30.0f}},
                                                   Vector3f{{3.0f, 4.0f, 5.0f}}),
              (collision::CellCoord{4, 5, 6}));
    EXPECT_EQ(collision::calculate_grid_dimensions(Vector3f{{0.0f, 10.0f, 10.0f}},
                                                   Vector3f{{1.0f, 1.0f, 1.0f}}),
              (collision::CellCoord{0, 10, 10}));
    EXPECT_EQ(collision::calculate_grid_dimensions(
                  Vector3f{{std::numeric_limits<float>::max(), 1.0f, 1.0f}},
                  Vector3f{{std::numeric_limits<float>::denorm_min(), 1.0f, 1.0f}}),
              (collision::CellCoord{0, 1, 1}));
}

} // namespace tests
