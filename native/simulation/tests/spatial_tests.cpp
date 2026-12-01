#include "ioj/sim/collision/collision_grid.h"
#include "ioj/sim/collision/trace_hits.h"

#include <gtest/gtest.h>

#include <cstdint>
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

TEST(NativeSoa, SwapRemovalKeepsTraceHitColumnsAligned) {
    TraceHits hits;
    // Refresh columns after each owner resize.
    for (std::int32_t index{}; index < 6; ++index) {
        hits.add_defaulted(1);
        auto const columns{hits.view()};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-loop-view-accessor-call"
#endif
        columns.view_locations().xs()[index] = static_cast<float>(index);
        columns.view_locations().ys()[index] = static_cast<float>(index + 10);
        columns.view_locations().zs()[index] = static_cast<float>(index + 20);
        columns.entities()[index] = EntityId::from_raw(static_cast<std::uint32_t>(index + 100));
        columns.static_geometry_indices()[index] = collision::StaticGeometryIndex{
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
            static_cast<collision::StaticGeometryIndex::value_type>(index + 200)};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-loop-view-accessor-call"
#endif
        columns.hits()[index] = TraceHit{static_cast<TraceHit::value_type>(index % 2)};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
    }

    hits.remove_at_swap(2, 3);

    ASSERT_EQ(hits.num(), 3);
    auto const columns{hits.const_view()};
    EXPECT_EQ(columns.view_locations().xs()[0], 0.0f);
    EXPECT_EQ(columns.view_locations().xs()[1], 1.0f);
    EXPECT_EQ(columns.view_locations().xs()[2], 5.0f);
    EXPECT_EQ(columns.entities()[2], EntityId::from_raw(105));
    EXPECT_EQ(columns.static_geometry_indices()[2].value(), 205);
    EXPECT_EQ(columns.hits()[2].value(), 1);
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
