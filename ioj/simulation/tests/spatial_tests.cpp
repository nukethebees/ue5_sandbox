#include <ioj/levels/collision_grid_geometry.h>
#include <ioj/sim/collision/collision_data.h>
#include <ioj/world_aabb.h>

#include <gtest/gtest.h>

#include <limits>

namespace ioj::sim::tests {

TEST(CellCoordBounds, IncludesBothEndpointsAndRejectsInvertedBounds) {
    CellCoordBounds const bounds{{1, 2, 3}, {4, 5, 6}};
    EXPECT_TRUE(bounds.contains(bounds.min));
    EXPECT_TRUE(bounds.contains(bounds.max));
    EXPECT_FALSE(bounds.contains({4, 5, 7}));

    CellCoordBounds const empty{{}, {-1, -1, -1}};
    EXPECT_FALSE(empty.contains({}));
}

TEST(WorldAabb, TouchingBoxesOverlapInBothDirections) {
    WorldAabb const first{{0.f, 1.f, 2.f}, {3.f, 4.f, 5.f}};
    WorldAabb const touching{{3.f, 4.f, 5.f}, {6.f, 7.f, 8.f}};
    EXPECT_TRUE(first.overlaps(touching.min, touching.max));
    EXPECT_TRUE(touching.overlaps(first.min, first.max));

    WorldAabb const separated{{3.f, 5.f, 5.f}, {6.f, 7.f, 8.f}};
    EXPECT_FALSE(first.overlaps(separated.min, separated.max));
}

TEST(CollisionGrid, ValidatesDimensionsCellSizeCellCountAndExtents) {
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
    auto const grid{
        try_make_grid_spec({2000000.f, 2000000.f, 100000.f}, {5000.f, 5000.f, 20000.f})};
    ASSERT_TRUE(grid);
    EXPECT_EQ(grid->get().dimensions, (CellCoord{400, 400, 5}));
    auto const rounded{try_make_grid_spec({10.1f, 20.f, 30.f}, {3.f, 4.f, 5.f})};
    ASSERT_TRUE(rounded);
    EXPECT_EQ(rounded->get().dimensions, (CellCoord{4, 5, 6}));
    EXPECT_FALSE(try_make_grid_spec({0.f, 10.f, 10.f}, {1.f, 1.f, 1.f}));
}

} // namespace tests
