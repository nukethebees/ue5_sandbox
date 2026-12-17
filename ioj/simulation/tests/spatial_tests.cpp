#include "ioj/sim/collision/collision_grid.h"
#include <ioj/levels/collision_grid_geometry.h>

#include <gtest/gtest.h>

#include <limits>

namespace ioj::sim::tests {

TEST(CollisionGrid, ValidatesDimensionsCellSizeCellCountAndExtents) {
    using collision::ValidCollisionGridSpec;
    using Limits = std::numeric_limits<float>;
    Vector3f const cell{5000.f, 5000.f, 20000.f};
    EXPECT_TRUE(ValidCollisionGridSpec::valid({{2, 3, 4}, cell}));
    EXPECT_FALSE(ValidCollisionGridSpec::valid({{0, 3, 4}, cell}));
    EXPECT_FALSE(ValidCollisionGridSpec::valid({{-1, 3, 4}, cell}));
    EXPECT_FALSE(ValidCollisionGridSpec::valid({{std::numeric_limits<int>::max(), 2, 1}, cell}));
    for (auto const invalid :
         {0.f, -1.f, Limits::quiet_NaN(), Limits::infinity(), -Limits::infinity(), Limits::max()}) {
        EXPECT_FALSE(ValidCollisionGridSpec::valid({{2, 3, 4}, {invalid, 1.f, 1.f}})) << invalid;
    }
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
