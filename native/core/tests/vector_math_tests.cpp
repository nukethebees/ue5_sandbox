#include <ioj/vector_math.h>
#include <ioj/vector_value_math.h>

#include <gtest/gtest.h>

#include <array>
#include <limits>

TEST(NativeCoreVectorMath, ComparesWithinTolerance) {
    ioj::Vector3f const reference{1.f, 2.f, 3.f};
    EXPECT_TRUE(ioj::almost_equal(reference, ioj::Vector3f{1.f, 2.00005f, 3.f}, 1.e-4f));
    EXPECT_FALSE(ioj::almost_equal(reference, ioj::Vector3f{1.f, 2.001f, 3.f}, 1.e-4f));
    EXPECT_TRUE(ioj::almost_equal(ioj::Vector2d{1, 2}, ioj::Vector2d{1.5, 2}, 0.5));
    EXPECT_FALSE(ioj::almost_equal(ioj::Vector2d{1, 2}, ioj::Vector2d{1, 2.5}, 0.25));

    ioj::Vector<float, 1> const nan{std::numeric_limits<float>::quiet_NaN()};
    EXPECT_FALSE(ioj::almost_equal(nan, nan, 1.e-4f));
}

TEST(NativeCoreVectorMath, ComputesScalarMetrics) {
    EXPECT_FLOAT_EQ(ioj::native_math::size_squared(3.0f, 4.0f, 12.0f), 169.0f);
    EXPECT_EQ(ioj::native_math::dot_product(1, -1, 2, 2, 1, -1), -1);
}

TEST(NativeCoreVectorMath, ProducesDirectionsDistancesAndRotations) {
    std::array<float, 2> const from_x{0.0f, 1.0f};
    std::array<float, 2> const from_y{0.0f, 1.0f};
    std::array<float, 2> const from_z{0.0f, 1.0f};
    std::array<float, 2> const to_x{3.0f, 1.0f};
    std::array<float, 2> const to_y{4.0f, 1.0f};
    std::array<float, 2> const to_z{0.0f, 1.0f};
    std::array<float, 2> out_x{};
    std::array<float, 2> out_y{};
    std::array<float, 2> out_z{};
    std::array<float, 2> distances{};

    ioj::native_math::direction_and_distance(out_x.data(),
                                             out_y.data(),
                                             out_z.data(),
                                             distances.data(),
                                             from_x.data(),
                                             from_y.data(),
                                             from_z.data(),
                                             to_x.data(),
                                             to_y.data(),
                                             to_z.data(),
                                             2);

    EXPECT_FLOAT_EQ(out_x[0], 0.6f);
    EXPECT_FLOAT_EQ(out_y[0], 0.8f);
    EXPECT_FLOAT_EQ(distances[0], 5.0f);
    EXPECT_FLOAT_EQ(out_x[1], 0.0f);
    EXPECT_FLOAT_EQ(distances[1], 0.0f);

    std::array<float, 1> pitch{};
    std::array<float, 1> yaw{};
    std::array<float, 1> roll{};
    std::array<float, 1> const x{0.0f};
    std::array<float, 1> const y{1.0f};
    std::array<float, 1> const z{0.0f};
    ioj::native_math::to_rotations(
        pitch.data(), yaw.data(), roll.data(), x.data(), y.data(), z.data(), 1);
    EXPECT_NEAR(yaw[0], 90.0f, 1.0e-5f);
    EXPECT_FLOAT_EQ(pitch[0], 0.0f);
    EXPECT_FLOAT_EQ(roll[0], 0.0f);
}
