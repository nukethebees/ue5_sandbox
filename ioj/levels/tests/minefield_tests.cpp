#include <ioj/levels/minefield.h>
#include <ioj/vector_value_math.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <span>

namespace ioj::levels::tests {
TEST(Minefield, BoxCapacityIncludesClearanceAndPivot) {
    settings::MeshBounds const mine{{1, 0, 0}, {5, 5, 5}};
    Minefield field{{100, 0, 0}, MinefieldShape::Box, {16, 5, 5}, 0, 4};
    VirtualArray<Vector3f> positions;
    ASSERT_EQ(append_minefield_positions(field, mine, positions), 3U);
    ASSERT_EQ(positions.size(), 3U);
    EXPECT_FLOAT_EQ(positions[0].x(), 88.f);
    EXPECT_FLOAT_EQ(positions[2].x(), 110.f);
    field.count = 3;
    ASSERT_EQ(append_minefield_positions(field, mine, positions), 3U);
    ASSERT_EQ(positions.size(), 6U);
    EXPECT_TRUE(std::ranges::equal(std::span{positions}.first(3), std::span{positions}.last(3)));
    field.half_extents.z() = 4;
    EXPECT_EQ(append_minefield_positions(field, mine, positions), 0U);
    EXPECT_EQ(positions.size(), 6U);
}

TEST(Minefield, NarrowSphereFitsCentralRow) {
    settings::MeshBounds const mine{{}, {5, 5, 5}};
    Minefield const field{{}, MinefieldShape::Sphere, {}, 13.f, 4};
    VirtualArray<Vector3f> positions;
    EXPECT_EQ(append_minefield_positions(field, mine, positions), 2U);
    EXPECT_EQ(positions.size(), 2U);
}

TEST(Minefield, SphereContainsFullBoxesWithoutContacts) {
    settings::MeshBounds const mine{{}, {3, 4, 5}};
    Minefield const field{{}, MinefieldShape::Sphere, {}, 50, 75};
    VirtualArray<Vector3f> positions;
    ASSERT_EQ(append_minefield_positions(field, mine, positions), 75U);
    ASSERT_EQ(positions.size(), 75U);
    VirtualArray<Vector3f> repeated;
    append_minefield_positions(field, mine, repeated);
    EXPECT_TRUE(std::ranges::equal(positions, repeated));
    for (auto const& p : positions) {
        Vector3f const corner{std::abs(p.x()) + 3, std::abs(p.y()) + 4, std::abs(p.z()) + 5};
        EXPECT_LE(size_squared(corner), 2500.f);
        for (auto const& q : positions) {
            if (&p != &q) {
                auto const d{p - q};
                EXPECT_TRUE(std::abs(d.x()) > 6 || std::abs(d.y()) > 8 || std::abs(d.z()) > 10);
            }
        }
    }
}
}
