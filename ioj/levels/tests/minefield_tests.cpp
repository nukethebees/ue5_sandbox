#include <ioj/levels/minefield.h>
#include <ioj/vector_value_math.h>

#include <gtest/gtest.h>

#include <cmath>

namespace ioj::levels::tests {
TEST(Minefield, BoxCapacityIncludesClearanceAndPivot) {
    settings::MeshBounds const mine{{1, 0, 0}, {5, 5, 5}};
    Minefield field{{100, 0, 0}, MinefieldShape::Box, {16, 5, 5}, 0, 4};
    auto const positions{minefield_positions(field, mine)};
    ASSERT_EQ(positions.size(), 3U);
    EXPECT_FLOAT_EQ(positions.front().x(), 88.f);
    EXPECT_FLOAT_EQ(positions.back().x(), 110.f);
    field.count = 3;
    EXPECT_EQ(positions, minefield_positions(field, mine));
    field.half_extents.z() = 4;
    EXPECT_TRUE(minefield_positions(field, mine).empty());
}

TEST(Minefield, NarrowSphereFitsCentralRow) {
    settings::MeshBounds const mine{{}, {5, 5, 5}};
    Minefield const field{{}, MinefieldShape::Sphere, {}, 13.f, 4};
    auto const positions{minefield_positions(field, mine)};
    EXPECT_EQ(positions.size(), 2U);
}

TEST(Minefield, SphereContainsFullBoxesWithoutContacts) {
    settings::MeshBounds const mine{{}, {3, 4, 5}};
    Minefield const field{{}, MinefieldShape::Sphere, {}, 50, 75};
    auto const positions{minefield_positions(field, mine)};
    ASSERT_EQ(positions.size(), 75U);
    EXPECT_EQ(positions, minefield_positions(field, mine));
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
