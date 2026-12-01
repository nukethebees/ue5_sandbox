#include "arithmetic.h"
#include "components.h"

#include <gtest/gtest.h>

#include <array>
#include <cstdint>

TEST(KernelStandardAnchors, PreservesNonCommutativeOperandOrder) {
    std::array<std::int32_t, 3> values{12, -9, 3};
    std::array<std::int32_t, 3> const rhs{2, 4, 8};

    kernel_tests::half_difference_in_place(values, rhs);

    EXPECT_EQ(values, (std::array<std::int32_t, 3>{5, -6, -2}));
}

TEST(KernelStandardAnchors, SupportsFixedWidthUnsignedTypes) {
    std::array<std::uint32_t, 2> const lhs{1, 8};
    std::array<std::uint32_t, 2> const rhs{2, 2};
    std::array<std::uint32_t, 2> out{};

    kernel_tests::half_difference(lhs, rhs, out);

    EXPECT_EQ(out, (std::array<std::uint32_t, 2>{0x7fffffffu, 3u}));
}

TEST(KernelStandardAnchors, PreservesFloatingPointGrouping) {
    std::array<float, 1> const a{1.0e20f};
    std::array<float, 1> const b{-1.0e20f};
    std::array<float, 1> const c{3.0f};
    std::array<float, 1> out{};

    kernel_tests::grouped_sum(a, b, c, out);

    EXPECT_EQ(out[0], 3.0f);
}

TEST(KernelStandardAnchors, LerpsEachComponentWithScalarAndArrayAlpha) {
    std::array<float, 3> x{0.f, 10.f, -4.f};
    std::array<float, 3> y{5.f, 10.f, 4.f};
    std::array<float, 3> const target_x{8.f, 2.f, 4.f};
    std::array<float, 3> const target_y{15.f, 0.f, 12.f};
    std::array<float, 3> out_x{};
    std::array<float, 3> out_y{};

    kernel_tests::lerp(x, y, target_x, target_y, .5f, out_x, out_y);
    EXPECT_EQ(out_x, (std::array<float, 3>{4.f, 6.f, 0.f}));
    EXPECT_EQ(out_y, (std::array<float, 3>{10.f, 5.f, 8.f}));

    std::array<float, 3> const alpha{0.f, .5f, 1.5f};
    kernel_tests::lerp_in_place(x, y, target_x, target_y, alpha);
    EXPECT_EQ(x, (std::array<float, 3>{0.f, 6.f, 8.f}));
    EXPECT_EQ(y, (std::array<float, 3>{5.f, 5.f, 16.f}));
}

TEST(KernelStandardInvariants, AcceptsAliasedReadOnlyInputs) {
    std::array<std::int32_t, 2> const input{2, 4};
    std::array<std::int32_t, 2> out{1, 1};
    kernel_tests::half_difference(input, input, out);
    EXPECT_EQ(out, (std::array<std::int32_t, 2>{0, 0}));
}

TEST(KernelStandardInvariants, RejectsAliasedReadOnlyInputsWhenPairwiseDisjoint) {
    std::array<float, 2> input{};
    std::array<float, 2> other{};
    std::array<float, 2> out{};
    EXPECT_DEATH_IF_SUPPORTED(kernel_tests::grouped_sum(input, input, other, out), "");
}

TEST(KernelStandardInvariants, RejectsUnequalLengths) {
    std::array<std::int32_t, 2> lhs{};
    std::array<std::int32_t, 1> rhs{};
    EXPECT_DEATH_IF_SUPPORTED(kernel_tests::half_difference_in_place(lhs, rhs), "");
}

TEST(KernelStandardInvariants, RejectsOverlappingOutput) {
    std::array<std::int32_t, 2> lhs{};
    std::array<std::int32_t, 2> rhs{};
    EXPECT_DEATH_IF_SUPPORTED(kernel_tests::half_difference(lhs, rhs, lhs), "");
}

TEST(KernelStandardInvariants, RejectsOverlappingInPlaceInput) {
    std::array<std::int32_t, 2> storage{};
    EXPECT_DEATH_IF_SUPPORTED(kernel_tests::half_difference_in_place(storage, storage), "");
}
