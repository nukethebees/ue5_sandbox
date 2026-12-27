#include <gtest/gtest.h>
#include <soa/types.hpp>

#include <cstdint>
#include <type_traits>
#include <utility>

namespace ioj::soa_tests {
using namespace soa_fixture;

auto payload_offset(auto* pointer) -> std::uintptr_t {
    return reinterpret_cast<std::uintptr_t>(pointer) % 65536;
}

TEST(Soa, AccessesQualifiedPointersAndOffsetsInStaggeredColumns) {
    static_assert(VectorGroups::max_size() == 536'870'832u);
    Vectors rows;
    EXPECT_EQ(rows.size(), 0u);
    EXPECT_EQ(rows.capacity(), 0u);
    EXPECT_EQ(rows.xs(), nullptr);
    EXPECT_EQ(rows.ys(), nullptr);
    EXPECT_EQ(rows.zs(), nullptr);
    static_assert(std::is_same_v<decltype(rows.xs()), float*>);
    static_assert(std::is_same_v<decltype(rows.xs(0)), float*>);

    rows.reserve(3);
    EXPECT_EQ(rows.capacity(), 16'352u);
    constexpr auto stride{(2ull << 30) + (64ull << 10)};
    auto const base{reinterpret_cast<std::uintptr_t>(rows.xs())};
    EXPECT_EQ(reinterpret_cast<std::uintptr_t>(rows.ys()), base + stride + 64);
    EXPECT_EQ(reinterpret_cast<std::uintptr_t>(rows.zs()), base + 2 * stride + 128);
    EXPECT_EQ(payload_offset(rows.xs()), 0u);
    EXPECT_EQ(payload_offset(rows.ys()), 64u);
    EXPECT_EQ(payload_offset(rows.zs()), 128u);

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

TEST(Soa, ResizesWithoutRelocatingColumnsOrClearingRows) {
    Vectors rows;
    rows.resize_uninitialised(0);
    EXPECT_EQ(rows.size(), 0u);
    EXPECT_EQ(rows.capacity(), 0u);
    EXPECT_EQ(rows.xs(), nullptr);
    EXPECT_EQ(rows.ys(), nullptr);
    EXPECT_EQ(rows.zs(), nullptr);

    rows.resize_uninitialised(2);
    ASSERT_EQ(rows.size(), 2u);
    ASSERT_GE(rows.capacity(), 2u);
    auto* const xs{rows.xs()};
    auto* const ys{rows.ys()};
    auto* const zs{rows.zs()};
    set_vector(xs, ys, zs, 10);
    set_vector(xs + 1, ys + 1, zs + 1, 20);

    auto const last{rows.capacity()};
    auto const grown_size{last + 1};
    rows.resize_uninitialised(grown_size);
    ASSERT_EQ(rows.size(), grown_size);
    ASSERT_GE(rows.capacity(), grown_size);
    auto const capacity{rows.capacity()};
    auto const expect_storage = [&] {
        EXPECT_EQ(rows.capacity(), capacity);
        EXPECT_EQ(rows.xs(), xs);
        EXPECT_EQ(rows.ys(), ys);
        EXPECT_EQ(rows.zs(), zs);
    };
    expect_storage();
    expect_vector(rows.xs(), rows.ys(), rows.zs(), 10);
    expect_vector(rows.xs(1), rows.ys(1), rows.zs(1), 20);
    set_vector(rows.xs(last), rows.ys(last), rows.zs(last), 30);

    auto const expect_values = [&] {
        expect_vector(rows.xs(), rows.ys(), rows.zs(), 10);
        expect_vector(rows.xs(1), rows.ys(1), rows.zs(1), 20);
        expect_vector(rows.xs(last), rows.ys(last), rows.zs(last), 30);
    };
    rows.resize_uninitialised(1);
    EXPECT_EQ(rows.size(), 1u);
    expect_storage();
    rows.resize_uninitialised(grown_size);
    ASSERT_EQ(rows.size(), grown_size);
    expect_storage();
    expect_values();

    rows.unchecked_resize(0);
    EXPECT_EQ(rows.size(), 0u);
    expect_storage();
    rows.unchecked_resize(capacity);
    ASSERT_EQ(rows.size(), capacity);
    expect_storage();
    expect_values();
}

TEST(Soa, InsertsDistinctNestedGroupsAtTheSharedRowOffset) {
    SingleRows rows;
    rows.reserve(3);
    ASSERT_EQ(rows.capacity(), 16'288u);
    auto* const values{rows.values()};
    auto* const velocities_zs{rows.velocities_zs()};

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

    rows.reserve(16'289);
    ASSERT_EQ(rows.capacity(), 32'672u);
    ASSERT_EQ(rows.size(), 3u);
    ASSERT_EQ(rows.values(), values);
    ASSERT_EQ(rows.velocities_zs(), velocities_zs);
    EXPECT_EQ(values[0], 42);
    EXPECT_EQ(velocities_zs[2], 23.0f);

    ASSERT_EQ(rows.unchecked_add_uninitialised(rows.capacity() - rows.size()), 3u);
    auto const last{rows.size() - 1};
    values[last] = 99;
    set_vector(rows.positions_xs(last), rows.positions_ys(last), rows.positions_zs(last), 30);
    set_vector(rows.velocities_xs(last), rows.velocities_ys(last), rows.velocities_zs(last), 40);
    EXPECT_EQ(*read_only.values(last), 99);
    expect_vector(rows.positions_xs(last), rows.positions_ys(last), rows.positions_zs(last), 30);
    expect_vector(rows.velocities_xs(last), rows.velocities_ys(last), rows.velocities_zs(last), 40);
}

TEST(Soa, StoresOddSizedAndOveralignedElements) {
    static_assert(!std::is_default_constructible_v<Aligned64>);
    static_assert(SingleAlignmentRows::max_size() == 33'554'422u);
    SingleAlignmentRows rows;
    rows.reserve(5);
    auto const first{rows.unchecked_add_uninitialised(1)};
    rows.aligned32()[first] = Aligned32{32};
    rows.aligned64()[first] = Aligned64{64};
    EXPECT_EQ(payload_offset(rows.aligned32()), 3u * 64);
    EXPECT_EQ(payload_offset(rows.aligned64()), 10u * 64);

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
    EXPECT_EQ(rows.bytes()[1], 8);
    EXPECT_EQ(rows.odd_first()[1].bytes[2], 3);
    EXPECT_EQ(rows.odd_second()[1].bytes[0], 4);
    expect_vector(rows.nested_starts_xs(1), rows.nested_starts_ys(1), rows.nested_starts_zs(1), 11);
    expect_vector(rows.nested_ends_xs(1), rows.nested_ends_ys(1), rows.nested_ends_zs(1), 22);
    EXPECT_EQ(rows.aligned64()[1].value, 128);
}

TEST(Soa, GrowsToTheSmallestUsableCapacityWithoutRelocatingColumns) {
    SingleAlignmentRows rows;
    rows.reserve(1);
    ASSERT_EQ(rows.capacity(), 1'014u);
    auto* const aligned{rows.aligned64()};
    auto* const smaller{rows.aligned32()};
    auto* const first{rows.odd_first()};
    auto* const second{rows.odd_second()};
    auto* const ends_zs{rows.nested_ends_zs()};

    auto const fill_new_rows = [&] {
        auto const begin{rows.size()};
        auto const end{rows.capacity()};
        ASSERT_EQ(rows.unchecked_add_uninitialised(end - begin), begin);
        for (auto i{begin}; i < end; ++i) {
            aligned[i] = Aligned64{static_cast<std::int32_t>(i)};
            smaller[i] = Aligned32{static_cast<std::int32_t>(i + 1)};
            first[i] = OddBytes{{1, 2, 3}};
            second[i] = OddBytes{{4, 5, 6}};
            ends_zs[i] = static_cast<float>(i);
        }
    };
    ASSERT_NO_FATAL_FAILURE(fill_new_rows());

    struct Step {
        std::uint32_t required;
        std::uint32_t capacity;
    };
    constexpr Step steps[]{{1'015, 2'038},
                           {2'039, 2'042},
                           {21'802, 21'802},
                           {21'803, 22'518},
                           {22'519, 22'522},
                           {66'000, 66'550}};
    for (auto const step : steps) {
        auto const previous{rows.size()};
        rows.reserve(step.required);
        ASSERT_EQ(rows.capacity(), step.capacity);
        ASSERT_EQ(rows.size(), previous);
        ASSERT_EQ(rows.aligned64(), aligned);
        ASSERT_EQ(rows.aligned32(), smaller);
        ASSERT_EQ(rows.odd_first(), first);
        ASSERT_EQ(rows.odd_second(), second);
        ASSERT_EQ(rows.nested_ends_zs(), ends_zs);

        auto const last{previous - 1};
        EXPECT_EQ(aligned[last].value, static_cast<std::int32_t>(last));
        EXPECT_EQ(smaller[last].value, static_cast<std::int32_t>(previous));
        EXPECT_EQ(first[last].bytes[2], 3);
        EXPECT_EQ(second[last].bytes[0], 4);
        EXPECT_EQ(ends_zs[last], static_cast<float>(last));
        ASSERT_NO_FATAL_FAILURE(fill_new_rows());
        EXPECT_EQ(aligned[step.capacity - 1].value, static_cast<std::int32_t>(step.capacity - 1));
    }
}

TEST(Soa, SwapsEveryColumnAndReusesCommittedStorageAfterReset) {
    SingleRows rows;
    rows.reserve(3);
    auto const capacity{rows.capacity()};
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
    EXPECT_EQ(rows.capacity(), capacity);
    ASSERT_EQ(rows.unchecked_add_uninitialised(3), 0u);
    EXPECT_EQ(rows.values(), values);
    EXPECT_EQ(rows.values()[0], 1);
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

    SingleRows source;
    source.reserve(1);
    auto const capacity{source.capacity()};
    source.unchecked_add_uninitialised(1);
    auto* const values{source.values()};
    auto* const velocities_zs{source.velocities_zs()};
    values[0] = 8;
    set_vector(source.positions_xs(), source.positions_ys(), source.positions_zs(), 11);
    set_vector(source.velocities_xs(), source.velocities_ys(), source.velocities_zs(), 17);

    SingleRows moved{std::move(source)};
    EXPECT_EQ(source.size(), 0u);
    EXPECT_EQ(source.capacity(), 0u);
    EXPECT_EQ(source.max_size(), 536'870'816u);
    EXPECT_EQ(source.values(), nullptr);
    EXPECT_EQ(source.velocities_zs(), nullptr);
    EXPECT_EQ(moved.values(), values);
    EXPECT_EQ(moved.capacity(), capacity);

    SingleRows destination;
    destination.reserve(1);
    destination.unchecked_add_uninitialised(1);
    destination = std::move(moved);
    EXPECT_EQ(moved.size(), 0u);
    EXPECT_EQ(moved.capacity(), 0u);
    EXPECT_EQ(moved.max_size(), 536'870'816u);
    EXPECT_EQ(moved.values(), nullptr);
    EXPECT_EQ(moved.velocities_zs(), nullptr);

    source.reserve(1);
    moved.reserve(1);
    ASSERT_EQ(source.unchecked_add_uninitialised(1), 0u);
    ASSERT_EQ(moved.unchecked_add_uninitialised(1), 0u);
    source.values()[0] = 42;
    moved.values()[0] = 43;
    EXPECT_EQ(source.values()[0], 42);
    EXPECT_EQ(moved.values()[0], 43);

    auto& alias{destination};
    destination = std::move(alias);
    ASSERT_EQ(destination.size(), 1u);
    EXPECT_EQ(destination.capacity(), capacity);
    EXPECT_EQ(destination.values(), values);
    EXPECT_EQ(destination.values()[0], 8);
    EXPECT_EQ(destination.velocities_zs(), velocities_zs);
    expect_vector(
        destination.positions_xs(), destination.positions_ys(), destination.positions_zs(), 11);
    expect_vector(
        destination.velocities_xs(), destination.velocities_ys(), destination.velocities_zs(), 17);
}

TEST(Soa, ReservesLazilyAndRejectsRequestsAboveTheStaticMaximum) {
    static_assert(Counts::max_size() == 536'870'912u);
    Counts rows;
    rows.reserve(0);
    EXPECT_EQ(rows.capacity(), 0u);
    EXPECT_EQ(rows.unchecked_add_uninitialised(0), 0u);
    EXPECT_EQ(rows.size(), 0u);
    EXPECT_EQ(rows.count(), nullptr);
    EXPECT_EQ(rows.count(0), nullptr);
    EXPECT_EQ(std::as_const(rows).count(0), nullptr);
    EXPECT_DEATH(rows.reserve(Counts::max_size() + 1), "Table reservation exceeded");
    EXPECT_DEATH(rows.resize_uninitialised(Counts::max_size() + 1), "Table reservation exceeded");

    rows.reserve(1);
    ASSERT_EQ(rows.capacity(), 16'384u);
    rows.unchecked_add_uninitialised(rows.capacity());
    rows.count()[16'383] = 42;
    auto* const captured{rows.count()};
    rows.reserve(16'385);
    ASSERT_EQ(rows.capacity(), 32'768u);
    ASSERT_EQ(rows.unchecked_add_uninitialised(3), 16'384u);
    EXPECT_EQ(rows.count(), captured);
    EXPECT_EQ(captured[16'383], 42u);
    EXPECT_EQ(rows.size(), 16'387u);
    EXPECT_EQ(rows.unchecked_add_uninitialised(0), rows.size());
    EXPECT_EQ(rows.count(rows.size()), rows.count() + rows.size());
}
} // namespace ioj::soa_tests
