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
    auto const grid{
        collision::try_make_grid_spec({2000000.f, 2000000.f, 100000.f}, {5000.f, 5000.f, 20000.f})};
    ASSERT_TRUE(grid);
    EXPECT_EQ(grid->get().dimensions, (collision::CellCoord{400, 400, 5}));
    auto const rounded{collision::try_make_grid_spec({10.1f, 20.f, 30.f}, {3.f, 4.f, 5.f})};
    ASSERT_TRUE(rounded);
    EXPECT_EQ(rounded->get().dimensions, (collision::CellCoord{4, 5, 6}));
    EXPECT_FALSE(collision::try_make_grid_spec({0.f, 10.f, 10.f}, {1.f, 1.f, 1.f}));
    EXPECT_FALSE(
        collision::try_make_grid_spec({std::numeric_limits<float>::max(), 1.f, 1.f},
                                      {std::numeric_limits<float>::denorm_min(), 1.f, 1.f}));
}

} // namespace tests
