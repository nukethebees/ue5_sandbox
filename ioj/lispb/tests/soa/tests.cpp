#include <gtest/gtest.h>
#include <soa/types.hpp>

#include <cstdint>
#include <limits>
#include <type_traits>
#include <utility>

namespace ioj::soa_tests {
using namespace soa_fixture;

auto payload_offset(auto* pointer) -> std::uintptr_t {
    return reinterpret_cast<std::uintptr_t>(pointer) % 65536;
}

TEST(Soa, AccessesQualifiedPointersAndOffsetsInStaggeredColumns) {
    Vectors rows{20'000};
    EXPECT_EQ(rows.capacity(), 0u);
    static_assert(std::is_same_v<decltype(rows.xs()), float*>);
    static_assert(std::is_same_v<decltype(rows.xs(0)), float*>);
    EXPECT_EQ(payload_offset(rows.xs()), 0u);
    EXPECT_EQ(payload_offset(rows.ys()), 64u);
    EXPECT_EQ(payload_offset(rows.zs()), 128u);

    rows.reserve(3);
    EXPECT_EQ(rows.capacity(), 16'352u);
    ASSERT_EQ(rows.unchecked_add_uninitialised(1), 0u);
    rows.xs()[0] = 17.0f;
    ASSERT_EQ(rows.unchecked_add_uninitialised(2), 1u);
    *rows.xs(1) = 42.0f;

    auto const& read_only{std::as_const(rows)};
    static_assert(std::is_same_v<decltype(read_only.xs()), float const*>);
    static_assert(std::is_same_v<decltype(read_only.xs(0)), float const*>);
    EXPECT_EQ(*read_only.xs(1), 42.0f);
    EXPECT_EQ(rows.xs()[0], 17.0f);
    EXPECT_EQ(rows.unchecked_add_uninitialised(0), 3u);
    EXPECT_EQ(rows.size(), 3u);
    EXPECT_EQ(rows.xs(3), rows.xs() + 3);
    EXPECT_EQ(read_only.ys(3), read_only.ys() + 3);
}

void set_vector(float* x, float* y, float* z, float first) {
    *x = first;
    *y = first + 1;
    *z = first + 2;
}

void expect_vector(float const* x, float const* y, float const* z, float first) {
    EXPECT_EQ(*x, first);
    EXPECT_EQ(*y, first + 1);
    EXPECT_EQ(*z, first + 2);
}

TEST(Soa, InsertsDistinctNestedGroupsAtTheSharedRowOffset) {
    SingleRows rows{8};
    rows.reserve(3);
    rows.unchecked_add_uninitialised(1);
    rows.values()[0] = 42;
    auto const first{rows.unchecked_add_uninitialised(2)};
    ASSERT_EQ(first, 1u);
    for (std::uint32_t i{}; i < 2; ++i) {
        rows.values(first)[i] = static_cast<std::int32_t>(i) + 7;
        set_vector(rows.positions_xs(first + i),
                   rows.positions_ys(first + i),
                   rows.positions_zs(first + i),
                   static_cast<float>(i) + 10);
        set_vector(rows.velocities_xs(first + i),
                   rows.velocities_ys(first + i),
                   rows.velocities_zs(first + i),
                   static_cast<float>(i) + 20);
    }

    auto const& read_only{std::as_const(rows)};
    static_assert(std::is_same_v<decltype(rows.positions_xs()), float*>);
    static_assert(std::is_same_v<decltype(rows.positions_xs(1)), float*>);
    static_assert(std::is_same_v<decltype(read_only.positions_xs()), float const*>);
    static_assert(std::is_same_v<decltype(read_only.positions_xs(1)), float const*>);
    ASSERT_EQ(read_only.size(), 3u);
    EXPECT_EQ(read_only.values()[0], 42);
    EXPECT_EQ(rows.values()[2], 8);
    expect_vector(
        read_only.positions_xs(1), read_only.positions_ys(1), read_only.positions_zs(1), 10);
    expect_vector(
        read_only.velocities_xs(2), read_only.velocities_ys(2), read_only.velocities_zs(2), 21);
    expect_vector(rows.positions_xs(2), rows.positions_ys(2), rows.positions_zs(2), 11);
}

TEST(Soa, StoresOddSizedAndOveralignedElements) {
    static_assert(!std::is_default_constructible_v<Aligned64>);
    SingleAlignmentRows rows{5};
    rows.reserve(5);
    auto const first{rows.unchecked_add_uninitialised(1)};
    rows.aligned32()[first] = Aligned32{32};
    rows.aligned64()[first] = Aligned64{64};
    rows.aligned256()[first] = Aligned256{256};
    EXPECT_EQ(payload_offset(rows.aligned32()), 3u * 64);
    EXPECT_EQ(payload_offset(rows.aligned64()), 10u * 64);
    EXPECT_EQ(payload_offset(rows.aligned256()), 11u * 256);

    auto const next{rows.unchecked_add_uninitialised(1)};
    *rows.bytes(next) = 8;
    *rows.odd_first(next) = OddBytes{{1, 2, 3}};
    *rows.odd_second(next) = OddBytes{{4, 5, 6}};
    set_vector(
        rows.nested_starts_xs(next), rows.nested_starts_ys(next), rows.nested_starts_zs(next), 11);
    set_vector(rows.nested_ends_xs(next), rows.nested_ends_ys(next), rows.nested_ends_zs(next), 22);
    *rows.aligned64(next) = Aligned64{128};
    EXPECT_EQ(rows.aligned32()[0].value, 32);
    EXPECT_EQ(rows.aligned64()[0].value, 64);
    EXPECT_EQ(rows.aligned256()[0].value, 256);
    EXPECT_EQ(rows.bytes()[1], 8);
    EXPECT_EQ(rows.odd_first()[1].bytes[2], 3);
    EXPECT_EQ(rows.odd_second()[1].bytes[0], 4);
    expect_vector(rows.nested_starts_xs(1), rows.nested_starts_ys(1), rows.nested_starts_zs(1), 11);
    expect_vector(rows.nested_ends_xs(1), rows.nested_ends_ys(1), rows.nested_ends_zs(1), 22);
    EXPECT_EQ(rows.aligned64()[1].value, 128);
}

TEST(Soa, GrowsToTheSmallestUsableCapacityWithoutRelocatingColumns) {
    SingleAlignmentRows rows{70'000};
    rows.reserve(1);
    ASSERT_EQ(rows.capacity(), 245u);
    rows.unchecked_add_uninitialised(1);
    rows.aligned256()[0] = Aligned256{99};
    auto* const aligned{rows.aligned256()};
    auto* const odd{rows.odd_second()};
    auto* const ends_zs{rows.nested_ends_zs()};

    struct Step {
        std::uint32_t required;
        std::uint32_t capacity;
    };
    // The 64-byte column fills at 1,014 and the second three-byte column at 21,802.
    constexpr Step steps[]{{501, 501},
                           {502, 757},
                           {1014, 1014},
                           {2060, 2293},
                           {21'802, 21'802},
                           {22'500, 22'517},
                           {33'000, 33'013},
                           {66'000, 66'037}};
    for (auto const step : steps) {
        rows.reserve(step.required);
        ASSERT_EQ(rows.capacity(), step.capacity);
        ASSERT_EQ(rows.aligned256(), aligned);
        ASSERT_EQ(rows.odd_second(), odd);
        ASSERT_EQ(rows.nested_ends_zs(), ends_zs);

        auto const previous{rows.size()};
        ASSERT_EQ(rows.unchecked_add_uninitialised(step.capacity - previous), previous);
        ASSERT_EQ(rows.size(), step.capacity);
        auto const last{step.capacity - 1};
        rows.aligned256()[last] = Aligned256{73};
        rows.odd_second()[last] = OddBytes{{1, 2, 3}};
        EXPECT_EQ(rows.aligned256()[last].value, 73);
        EXPECT_EQ(rows.odd_second()[last].bytes[2], 3);
        EXPECT_EQ(rows.aligned256()[0].value, 99);
    }
}

TEST(Soa, SwapsEveryColumnAndReusesCommittedStorageAfterReset) {
    SingleRows rows{3};
    rows.reserve(3);
    for (std::int32_t i{}; i < 3; ++i) {
        auto const first{rows.unchecked_add_uninitialised(1)};
        *rows.values(first) = i + 1;
        set_vector(rows.positions_xs(first),
                   rows.positions_ys(first),
                   rows.positions_zs(first),
                   static_cast<float>(i) + 10);
        set_vector(rows.velocities_xs(first),
                   rows.velocities_ys(first),
                   rows.velocities_zs(first),
                   static_cast<float>(i) + 20);
    }

    auto* const values{rows.values()};
    rows.unchecked_remove_at_swap(1);
    ASSERT_EQ(rows.size(), 2u);
    EXPECT_EQ(rows.values()[1], 3);
    expect_vector(rows.positions_xs(1), rows.positions_ys(1), rows.positions_zs(1), 12);
    expect_vector(rows.velocities_xs(1), rows.velocities_ys(1), rows.velocities_zs(1), 22);
    rows.unchecked_remove_at_swap(1);
    ASSERT_EQ(rows.size(), 1u);
    EXPECT_EQ(rows.values()[0], 1);
    expect_vector(rows.velocities_xs(), rows.velocities_ys(), rows.velocities_zs(), 20);

    rows.reset();
    EXPECT_EQ(rows.size(), 0u);
    EXPECT_EQ(rows.capacity(), 3u);
    ASSERT_EQ(rows.unchecked_add_uninitialised(3), 0u);
    EXPECT_EQ(rows.values(), values);
    rows.values()[1] = 42;
    rows.positions_zs()[2] = 7.0f;
    rows.velocities_xs()[0] = 8.0f;
    EXPECT_EQ(rows.values()[1], 42);
    EXPECT_EQ(*rows.positions_zs(2), 7.0f);
    EXPECT_EQ(*rows.velocities_xs(), 8.0f);
}

TEST(Soa, TransfersOwnershipAndEmptiesTheSource) {
    static_assert(!std::is_copy_constructible_v<SingleRows>);
    static_assert(!std::is_copy_assignable_v<SingleRows>);
    static_assert(std::is_nothrow_move_constructible_v<SingleRows>);
    static_assert(std::is_nothrow_move_assignable_v<SingleRows>);

    SingleRows source{12};
    source.reserve(1);
    source.unchecked_add_uninitialised(1);
    auto* const values{source.values()};
    auto* const velocities_zs{source.velocities_zs()};
    values[0] = 8;
    set_vector(source.positions_xs(), source.positions_ys(), source.positions_zs(), 11);
    set_vector(source.velocities_xs(), source.velocities_ys(), source.velocities_zs(), 17);

    SingleRows moved{std::move(source)};
    EXPECT_EQ(source.size(), 0u);
    EXPECT_EQ(source.capacity(), 0u);
    EXPECT_EQ(source.max_size(), 0u);
    EXPECT_EQ(source.values(), nullptr);
    EXPECT_EQ(moved.values(), values);

    SingleRows destination{1};
    destination.reserve(1);
    destination.unchecked_add_uninitialised(1);
    destination = std::move(moved);
    EXPECT_EQ(moved.size(), 0u);
    EXPECT_EQ(moved.capacity(), 0u);
    EXPECT_EQ(moved.max_size(), 0u);
    EXPECT_EQ(moved.velocities_zs(), nullptr);

    auto& alias{destination};
    destination = std::move(alias);
    ASSERT_EQ(destination.size(), 1u);
    EXPECT_EQ(destination.capacity(), 12u);
    EXPECT_EQ(destination.max_size(), 12u);
    EXPECT_EQ(destination.values()[0], 8);
    EXPECT_EQ(destination.velocities_zs(), velocities_zs);
    expect_vector(
        destination.positions_xs(), destination.positions_ys(), destination.positions_zs(), 11);
    expect_vector(
        destination.velocities_xs(), destination.velocities_ys(), destination.velocities_zs(), 17);
}

TEST(Soa, HandlesZeroAndExtremeRowLimits) {
    Counts empty{0};
    empty.reserve(0);
    EXPECT_EQ(empty.capacity(), 0u);
    EXPECT_EQ(empty.unchecked_add_uninitialised(0), 0u);
    EXPECT_EQ(empty.size(), 0u);
    EXPECT_EQ(empty.count(), nullptr);
    EXPECT_EQ(empty.count(0), nullptr);
    EXPECT_EQ(std::as_const(empty).count(0), nullptr);
    EXPECT_DEATH(empty.reserve(1), "Table reservation exceeded");

    constexpr auto maximum{std::numeric_limits<std::uint32_t>::max()};
    Counts large{maximum};
    EXPECT_EQ(large.max_size(), maximum);
    EXPECT_EQ(large.capacity(), 0u);
    large.reserve(1);
    ASSERT_EQ(large.capacity(), 16'384u);
    large.unchecked_add_uninitialised(1);
    large.count()[0] = maximum;
    EXPECT_EQ(large.count()[0], maximum);

    Counts exact{16'384};
    exact.reserve(exact.max_size());
    EXPECT_EQ(exact.capacity(), exact.max_size());

    Counts limited{16'387};
    limited.reserve(1);
    ASSERT_EQ(limited.capacity(), 16'384u);
    limited.unchecked_add_uninitialised(limited.capacity());
    limited.count()[16'383] = 42;
    auto* const captured{limited.count()};
    limited.reserve(16'385);
    ASSERT_EQ(limited.capacity(), limited.max_size());
    ASSERT_EQ(limited.unchecked_add_uninitialised(3), 16'384u);
    EXPECT_EQ(limited.count(), captured);
    EXPECT_EQ(captured[16'383], 42u);
    EXPECT_EQ(limited.size(), 16'387u);
    EXPECT_EQ(limited.unchecked_add_uninitialised(0), limited.max_size());
    EXPECT_EQ(limited.count(limited.size()), limited.count() + limited.max_size());
    EXPECT_DEATH(limited.reserve(16'388), "Table reservation exceeded");
}
} // namespace ioj::soa_tests
