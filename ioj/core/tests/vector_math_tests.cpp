#include <ioj/rotators3f.h>
#include <ioj/vector_math.h>
#include <ioj/vector_operations.h>
#include <ioj/vector_value_math.h>
#include <ioj/vector_views.h>
#include <ioj/vectors3f.h>

#include <gtest/gtest.h>

#include <array>
#include <limits>
#include <utility>

TEST(IojCoreVectorMath, CopiesVectorSlices) {
    ioj::Vectors3f vectors;
    auto const empty{ioj::vectors(vectors).slice(0, 0)};
    auto const empty_input{ioj::vectors(std::as_const(vectors)).slice(0, 0)};
    EXPECT_EQ(empty.size(), 0u);
    EXPECT_EQ(empty.xs(), nullptr);
    EXPECT_EQ(empty_input.size(), 0u);
    EXPECT_EQ(empty_input.xs(), nullptr);

    vectors.reserve(7);
    vectors.unchecked_add_uninitialised(7);
    auto const rows{ioj::vectors(vectors)};
    ioj::Vector3f const first{1, 2, 3};
    ioj::Vector3f const second{4, 5, 6};
    ioj::Vector3f const guard{7, 8, 9};
    rows.set(1, first);
    rows.set(2, second);
    rows.set(3, guard);
    rows.set(6, ioj::Vector3f{});

    auto const input{ioj::vectors(std::as_const(vectors))};
    ioj::copy_vectors(rows.slice(4, 2), input.slice(1, 2));

    EXPECT_EQ(input[3], guard);
    EXPECT_EQ(input[4], first);
    EXPECT_EQ(input[5], second);
    EXPECT_EQ(input[6], ioj::Vector3f{});
}

TEST(IojCoreVectorMath, ReadsAndWritesRotationSlices) {
    ioj::Rotators3f rotations;
    auto const empty{ioj::rotators(rotations).slice(0, 0)};
    auto const empty_input{ioj::rotators(std::as_const(rotations)).slice(0, 0)};
    EXPECT_EQ(empty.size(), 0u);
    EXPECT_EQ(empty.pitches(), nullptr);
    EXPECT_EQ(empty_input.size(), 0u);
    EXPECT_EQ(empty_input.pitches(), nullptr);

    rotations.reserve(4);
    rotations.unchecked_add_uninitialised(4);
    auto const rows{ioj::rotators(rotations)};
    rows.set(0, ioj::Rotator3f{});
    rows.set(3, ioj::Rotator3f{});

    auto const slice{rows.slice(1, 2)};
    ioj::Rotator3f const first{10, 20, 30};
    ioj::Rotator3f const second{-40, 50, -60};
    slice.set(0, first);
    slice.set(1, second);

    auto const input{ioj::rotators(std::as_const(rotations))};
    EXPECT_EQ(input.pitches()[1], first.pitch);
    EXPECT_EQ(input.yaws()[1], first.yaw);
    EXPECT_EQ(input.rolls()[1], first.roll);
    EXPECT_EQ(input[0], ioj::Rotator3f{});
    EXPECT_EQ(input[1], first);
    EXPECT_EQ(input[2], second);
    EXPECT_EQ(input[3], ioj::Rotator3f{});
}

TEST(IojCoreVectorMath, ComparesWithinTolerance) {
    ioj::Vector3f const reference{1.f, 2.f, 3.f};
    EXPECT_TRUE(ioj::almost_equal(reference, ioj::Vector3f{1.f, 2.00005f, 3.f}, 1.e-4f));
    EXPECT_FALSE(ioj::almost_equal(reference, ioj::Vector3f{1.f, 2.001f, 3.f}, 1.e-4f));
    EXPECT_TRUE(ioj::almost_equal(ioj::Vector2f{1, 2}, ioj::Vector2f{1.5, 2}, 0.5));
    EXPECT_FALSE(ioj::almost_equal(ioj::Vector2f{1, 2}, ioj::Vector2f{1, 2.5}, 0.25));

    ioj::Vector<float, 1> const nan{std::numeric_limits<float>::quiet_NaN()};
    EXPECT_FALSE(ioj::almost_equal(nan, nan, 1.e-4f));
}

TEST(IojCoreVectorMath, ProducesDirectionsDistancesAndRotations) {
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
