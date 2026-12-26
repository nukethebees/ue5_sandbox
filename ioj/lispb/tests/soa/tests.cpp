#include <ioj/math_types.h>

#include <gtest/gtest.h>
#include <soa/types.hpp>

#include <cstdint>
#include <limits>
#include <span>
#include <type_traits>
#include <utility>

namespace ioj::soa_tests {
using namespace soa_fixture;

auto payload_offset(auto* pointer) -> std::uintptr_t {
    return reinterpret_cast<std::uintptr_t>(pointer) % 65536;
}

TEST(Soa, CapturesQualifiedSpansAndSlicesStaggeredColumns) {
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
    auto const added{rows.view()};
    static_assert(std::is_same_v<decltype(added.xs()), std::span<float>>);
    auto const middle{added.slice(1, 1)};
    ASSERT_EQ(middle.size(), 1u);
    middle.xs()[0] = 42.0f;

    auto const& read_only{std::as_const(rows)};
    static_assert(std::is_same_v<decltype(read_only.xs()), float const*>);
    static_assert(std::is_same_v<decltype(read_only.xs(0)), float const*>);
    static_assert(std::is_same_v<decltype(read_only.view().xs()), std::span<float const>>);
    static_assert(
        std::is_same_v<decltype(read_only.view().slice(1, 1).ys()), std::span<float const>>);
    EXPECT_EQ(read_only.slice(1, 1).xs()[0], 42.0f);
    EXPECT_EQ(rows.xs()[0], 17.0f);
    EXPECT_EQ(rows.unchecked_add_uninitialised(0), 3u);
    EXPECT_EQ(rows.size(), 3u);
    EXPECT_EQ(rows.xs(3), rows.xs() + 3);
    EXPECT_EQ(read_only.ys(3), read_only.ys() + 3);
    EXPECT_TRUE(rows.slice(3, 0).ys().empty());
}

template <typename View>
concept CanSetPair = requires(View const view, ApiPair value) { view.set(0, value); };

TEST(Soa, ReadsAndWritesEquivalentValuesThroughViews) {
    static_assert(CanSetPair<ApiCoordinates::View<false>>);
    static_assert(!CanSetPair<ApiCoordinates::View<true>>);
    static_assert(!CanSetPair<EquivalentOwner::View<false>>);

    ApiOwner rows{3};
    rows.reserve(3);
    auto const& read_only{std::as_const(rows)};
    static_assert(std::is_same_v<decltype(rows.positions_xs()), float*>);
    static_assert(std::is_same_v<decltype(rows.positions_xs(1)), float*>);
    static_assert(std::is_same_v<decltype(read_only.positions_xs()), float const*>);
    static_assert(std::is_same_v<decltype(read_only.positions_xs(1)), float const*>);
    rows.unchecked_add_uninitialised(3);
    rows.positions().set(0, ApiPair{});
    auto const positions{rows.slice(1, 2).positions()};
    ApiPair const first{2.f, -3.f};
    ApiPair const second{5.f, 7.f};
    positions.set(0, first);
    *rows.positions_xs(2) = second.x;
    rows.positions_ys()[2] = second.y;
    EXPECT_EQ(positions.xs()[0], first.x);
    EXPECT_EQ(positions.ys()[0], first.y);
    auto const input{read_only.positions()};
    EXPECT_EQ(read_only.positions_xs(1), positions.xs().data());
    EXPECT_EQ(input[0], ApiPair{});
    EXPECT_EQ(input[1], first);
    EXPECT_EQ(input[2], second);

    AccessorOwner vectors{1};
    vectors.reserve(1);
    vectors.unchecked_add_uninitialised(1);
    auto const output{vectors.view()};
    Vector3f const vector{11.f, -13.f, 17.f};
    output.set(0, vector);
    EXPECT_EQ(output.horizontal()[0], vector.x());
    EXPECT_EQ(output.vertical()[0], vector.y());
    EXPECT_EQ(output.depth()[0], vector.z());
    EXPECT_EQ(std::as_const(vectors).view()[0], vector);

    EquivalentOwner unmapped{1};
    unmapped.reserve(1);
    unmapped.unchecked_add_uninitialised(1);
    unmapped.xs()[0] = second.x;
    unmapped.ys()[0] = second.y;
    EXPECT_EQ(unmapped.view()[0], second);
}

void set_vector(Vectors::View<false> row, float first) {
    row.xs()[0] = first;
    row.ys()[0] = first + 1;
    row.zs()[0] = first + 2;
}

void expect_vector(auto row, float first) {
    ASSERT_EQ(row.size(), 1u);
    EXPECT_EQ(row.xs()[0], first);
    EXPECT_EQ(row.ys()[0], first + 1);
    EXPECT_EQ(row.zs()[0], first + 2);
}

TEST(Soa, InsertsDistinctNestedGroupsAtTheSharedRowOffset) {
    SingleRows rows{8};
    rows.reserve(3);
    rows.unchecked_add_uninitialised(1);
    rows.values()[0] = 42;
    auto const first{rows.unchecked_add_uninitialised(2)};
    ASSERT_EQ(first, 1u);
    auto const added{rows.slice(first, 2)};
    ASSERT_EQ(added.size(), 2u);
    ASSERT_EQ(added.positions().size(), 2u);
    ASSERT_EQ(added.velocities().size(), 2u);
    for (std::uint32_t i{}; i < 2; ++i) {
        rows.values(first)[i] = static_cast<std::int32_t>(i) + 7;
        set_vector(added.positions().slice(i, 1), static_cast<float>(i) + 10);
        set_vector(added.velocities().slice(i, 1), static_cast<float>(i) + 20);
    }

    auto const view{std::as_const(rows).view()};
    static_assert(std::is_same_v<decltype(view.positions()), Vectors::View<true>>);
    ASSERT_EQ(view.size(), 3u);
    EXPECT_EQ(view.values()[0], 42);
    EXPECT_EQ(rows.values()[2], 8);
    expect_vector(view.positions().slice(1, 1), 10);
    expect_vector(view.slice(2, 1).velocities(), 21);
    expect_vector(rows.positions().slice(2, 1), 11);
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
    auto const second{rows.slice(next, 1)};
    second.bytes()[0] = 8;
    second.odd().first()[0] = OddBytes{{1, 2, 3}};
    second.odd().second()[0] = OddBytes{{4, 5, 6}};
    set_vector(second.nested().starts(), 11);
    set_vector(second.nested().ends(), 22);
    second.aligned64()[0] = Aligned64{128};
    EXPECT_EQ(rows.aligned32()[0].value, 32);
    EXPECT_EQ(rows.aligned64()[0].value, 64);
    EXPECT_EQ(rows.aligned256()[0].value, 256);
    EXPECT_EQ(rows.bytes()[1], 8);
    EXPECT_EQ(rows.odd().first()[1].bytes[2], 3);
    EXPECT_EQ(rows.odd().second()[1].bytes[0], 4);
    expect_vector(rows.nested().starts().slice(1, 1), 11);
    expect_vector(rows.nested().ends().slice(1, 1), 22);
    EXPECT_EQ(rows.aligned64()[1].value, 128);
}

TEST(Soa, GrowsToTheSmallestUsableCapacityWithoutRelocatingColumns) {
    SingleAlignmentRows rows{70'000};
    rows.reserve(1);
    ASSERT_EQ(rows.capacity(), 245u);
    rows.unchecked_add_uninitialised(1);
    rows.aligned256()[0] = Aligned256{99};
    auto const captured{rows.view()};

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
        ASSERT_EQ(rows.aligned256(), captured.aligned256().data());
        ASSERT_EQ(rows.odd_second(), captured.odd().second().data());
        ASSERT_EQ(rows.nested_ends_zs(), captured.nested().ends().zs().data());

        auto const previous{rows.size()};
        ASSERT_EQ(rows.unchecked_add_uninitialised(step.capacity - previous), previous);
        ASSERT_EQ(rows.size(), step.capacity);
        auto const last{step.capacity - 1};
        rows.aligned256()[last] = Aligned256{73};
        rows.odd_second()[last] = OddBytes{{1, 2, 3}};
        EXPECT_EQ(rows.view().aligned256().back().value, 73);
        EXPECT_EQ(rows.odd().second().back().bytes[2], 3);
        EXPECT_EQ(rows.aligned256()[0].value, 99);
        EXPECT_EQ(captured.size(), 1u);
        EXPECT_EQ(captured.nested().starts().xs().size(), 1u);
    }
}

TEST(Soa, SwapsEveryColumnAndReusesCommittedStorageAfterReset) {
    SingleRows rows{3};
    rows.reserve(3);
    for (std::int32_t i{}; i < 3; ++i) {
        auto const first{rows.unchecked_add_uninitialised(1)};
        auto const row{rows.slice(first, 1)};
        row.values()[0] = i + 1;
        set_vector(row.positions(), static_cast<float>(i) + 10);
        set_vector(row.velocities(), static_cast<float>(i) + 20);
    }

    auto* const values{rows.values()};
    rows.unchecked_remove_at_swap(1);
    ASSERT_EQ(rows.size(), 2u);
    EXPECT_EQ(rows.values()[1], 3);
    expect_vector(rows.positions().slice(1, 1), 12);
    expect_vector(rows.velocities().slice(1, 1), 22);
    rows.unchecked_remove_at_swap(1);
    ASSERT_EQ(rows.size(), 1u);
    EXPECT_EQ(rows.values()[0], 1);
    expect_vector(rows.velocities(), 20);

    rows.reset();
    EXPECT_EQ(rows.size(), 0u);
    EXPECT_EQ(rows.capacity(), 3u);
    ASSERT_EQ(rows.unchecked_add_uninitialised(3), 0u);
    EXPECT_EQ(rows.values(), values);
    rows.values()[1] = 42;
    rows.positions_zs()[2] = 7.0f;
    rows.velocities_xs()[0] = 8.0f;
    auto const reused{rows.view()};
    EXPECT_EQ(reused.values()[1], 42);
    EXPECT_EQ(reused.positions().zs()[2], 7.0f);
    EXPECT_EQ(reused.velocities().xs()[0], 8.0f);
}

TEST(Soa, TransfersOwnershipAndEmptiesTheSource) {
    static_assert(!std::is_copy_constructible_v<SingleRows>);
    static_assert(!std::is_copy_assignable_v<SingleRows>);
    static_assert(std::is_nothrow_move_constructible_v<SingleRows>);
    static_assert(std::is_nothrow_move_assignable_v<SingleRows>);

    SingleRows source{12};
    source.reserve(1);
    source.unchecked_add_uninitialised(1);
    auto const added{source.view()};
    added.values()[0] = 8;
    set_vector(added.positions(), 11);
    set_vector(added.velocities(), 17);

    SingleRows moved{std::move(source)};
    EXPECT_EQ(source.size(), 0u);
    EXPECT_EQ(source.capacity(), 0u);
    EXPECT_EQ(source.max_size(), 0u);
    EXPECT_EQ(source.values(), nullptr);
    EXPECT_EQ(moved.values(), added.values().data());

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
    EXPECT_EQ(destination.velocities_zs(), added.velocities().zs().data());
    expect_vector(destination.positions(), 11);
    expect_vector(destination.velocities(), 17);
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
    auto const captured{limited.view()};
    limited.reserve(16'385);
    ASSERT_EQ(limited.capacity(), limited.max_size());
    ASSERT_EQ(limited.unchecked_add_uninitialised(3), 16'384u);
    EXPECT_EQ(limited.count(), captured.count().data());
    EXPECT_EQ(captured.count().back(), 42u);
    EXPECT_EQ(limited.size(), 16'387u);
    EXPECT_EQ(limited.unchecked_add_uninitialised(0), limited.max_size());
    EXPECT_EQ(limited.count(limited.size()), limited.count() + limited.max_size());
    EXPECT_DEATH(limited.reserve(16'388), "Table reservation exceeded");
}
} // namespace ioj::soa_tests
