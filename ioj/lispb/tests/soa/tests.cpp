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
    EXPECT_EQ(payload_offset(rows.xs().data()), 0u);
    EXPECT_EQ(payload_offset(rows.ys().data()), 64u);
    EXPECT_EQ(payload_offset(rows.zs().data()), 128u);

    rows.reserve(3);
    EXPECT_EQ(rows.capacity(), 16'352u);
    auto const added{rows.unchecked_add_defaulted(3)};
    static_assert(std::is_same_v<decltype(added.xs()), std::span<float>>);
    auto const middle{added.slice(1, 1)};
    ASSERT_EQ(middle.size(), 1u);
    middle.xs()[0] = 42.0f;

    auto const& read_only{std::as_const(rows)};
    static_assert(std::is_same_v<decltype(read_only.xs()), std::span<float const>>);
    static_assert(
        std::is_same_v<decltype(read_only.view().slice(1, 1).ys()), std::span<float const>>);
    EXPECT_EQ(read_only.slice(1, 1).xs()[0], 42.0f);
    EXPECT_EQ(rows.xs()[0], 0.0f);
    EXPECT_EQ(rows.unchecked_add_defaulted(0).xs().data(), rows.xs().data() + 3);
    EXPECT_TRUE(rows.unchecked_add_uninitialised(0).ys().empty());
    EXPECT_EQ(rows.size(), 3u);
}

template <typename View>
concept CanSetPair = requires(View const view, ApiPair value) { view.set(0, value); };

TEST(Soa, ReadsAndWritesEquivalentValuesThroughViews) {
    static_assert(CanSetPair<ApiCoordinates::View<false>>);
    static_assert(!CanSetPair<ApiCoordinates::View<true>>);
    static_assert(!CanSetPair<EquivalentOwner::View<false>>);

    ApiOwner rows{3};
    rows.reserve(3);
    auto const positions{rows.unchecked_add_defaulted(3).slice(1, 2).positions()};
    ApiPair const first{2.f, -3.f};
    ApiPair const second{5.f, 7.f};
    positions.set(0, first);
    positions.set(1, second);
    EXPECT_EQ(positions.xs()[0], first.x);
    EXPECT_EQ(positions.ys()[0], first.y);
    auto const input{std::as_const(rows).positions()};
    EXPECT_EQ(input[0], ApiPair{});
    EXPECT_EQ(input[1], first);
    EXPECT_EQ(input[2], second);

    AccessorOwner vectors{1};
    vectors.reserve(1);
    auto const output{vectors.unchecked_add_uninitialised()};
    Vector3f const vector{11.f, -13.f, 17.f};
    output.set(0, vector);
    EXPECT_EQ(output.horizontal()[0], vector.x());
    EXPECT_EQ(output.vertical()[0], vector.y());
    EXPECT_EQ(output.depth()[0], vector.z());
    EXPECT_EQ(std::as_const(vectors).view()[0], vector);

    EquivalentOwner unmapped{1};
    unmapped.reserve(1);
    auto const pair{unmapped.unchecked_add_uninitialised()};
    pair.xs()[0] = second.x;
    pair.ys()[0] = second.y;
    EXPECT_EQ(pair[0], second);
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

TEST(Soa, AppendsDistinctNestedGroupsAtTheSharedRowOffset) {
    SingleRows rows{8};
    rows.reserve(3);
    rows.unchecked_add_defaulted();
    auto const added{rows.unchecked_add_uninitialised(2)};
    ASSERT_EQ(added.size(), 2u);
    ASSERT_EQ(added.positions().size(), 2u);
    ASSERT_EQ(added.velocities().size(), 2u);
    for (std::uint32_t i{}; i < 2; ++i) {
        added.values()[i] = static_cast<std::int32_t>(i) + 7;
        set_vector(added.positions().slice(i, 1), static_cast<float>(i) + 10);
        set_vector(added.velocities().slice(i, 1), static_cast<float>(i) + 20);
    }

    auto const view{std::as_const(rows).view()};
    static_assert(std::is_same_v<decltype(view.positions()), Vectors::View<true>>);
    ASSERT_EQ(view.size(), 3u);
    EXPECT_EQ(view.values()[0], 0);
    EXPECT_EQ(rows.values()[2], 8);
    expect_vector(view.positions().slice(1, 1), 10);
    expect_vector(view.slice(2, 1).velocities(), 21);
    expect_vector(rows.positions().slice(2, 1), 11);
}

TEST(Soa, ConstructsOddSizedAndOveralignedElements) {
    SingleAlignmentRows rows{5};
    rows.reserve(5);
    auto const first{rows.unchecked_add_defaulted()};
    EXPECT_EQ(first.bytes()[0], 0);
    EXPECT_EQ(first.odd().first()[0].bytes[2], 0);
    EXPECT_EQ(first.odd().second()[0].bytes[0], 0);
    EXPECT_EQ(first.nested().ends().ys()[0], 0.0f);
    EXPECT_EQ(first.aligned32()[0].value, 32);
    EXPECT_EQ(first.aligned64()[0].value, 64);
    EXPECT_EQ(first.aligned256()[0].value, 256);
    EXPECT_EQ(payload_offset(first.aligned32().data()), 3u * 64);
    EXPECT_EQ(payload_offset(first.aligned64().data()), 10u * 64);
    EXPECT_EQ(payload_offset(first.aligned256().data()), 11u * 256);

    auto const second{rows.unchecked_add_uninitialised()};
    second.bytes()[0] = 8;
    second.odd().first()[0] = OddBytes{{1, 2, 3}};
    second.odd().second()[0] = OddBytes{{4, 5, 6}};
    set_vector(second.nested().starts(), 11);
    set_vector(second.nested().ends(), 22);
    EXPECT_EQ(rows.bytes()[1], 8);
    EXPECT_EQ(rows.odd().first()[1].bytes[2], 3);
    EXPECT_EQ(rows.odd().second()[1].bytes[0], 4);
    expect_vector(rows.nested().starts().slice(1, 1), 11);
    expect_vector(rows.nested().ends().slice(1, 1), 22);
    EXPECT_EQ(second.aligned256()[0].value, 256);
}

TEST(Soa, GrowsToTheSmallestUsableCapacityWithoutRelocatingColumns) {
    SingleAlignmentRows rows{70'000};
    rows.reserve(1);
    ASSERT_EQ(rows.capacity(), 245u);
    rows.unchecked_add_defaulted().aligned256()[0].value = 99;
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
        ASSERT_EQ(rows.aligned256().data(), captured.aligned256().data());
        ASSERT_EQ(rows.odd().second().data(), captured.odd().second().data());
        ASSERT_EQ(rows.nested().ends().zs().data(), captured.nested().ends().zs().data());

        rows.unchecked_add_defaulted(rows.capacity() - rows.size());
        EXPECT_EQ(rows.aligned256().back().value, 256);
        EXPECT_EQ(rows.odd().second().back().bytes[2], 0);
        EXPECT_EQ(rows.aligned256().front().value, 99);
        EXPECT_EQ(captured.size(), 1u);
        EXPECT_EQ(captured.nested().starts().xs().size(), 1u);
    }
}

TEST(Soa, AppendsNestedColumnsFromMutableAndConstSlices) {
    SingleAlignmentRows source{3};
    source.reserve(3);
    auto const input{source.unchecked_add_defaulted(3)};
    for (std::uint32_t i{}; i < 3; ++i) {
        auto const row{input.slice(i, 1)};
        auto const value{static_cast<std::int32_t>(i)};
        row.bytes()[0] = static_cast<std::uint8_t>(i + 1);
        row.odd().first()[0] = OddBytes{{2, 3, 4}};
        row.odd().second()[0] = OddBytes{{5, 6, 7}};
        row.aligned32()[0].value = 100 + value;
        set_vector(row.nested().starts(), 10 + static_cast<float>(i));
        set_vector(row.nested().ends(), 20 + static_cast<float>(i));
        row.aligned64()[0].value = 200 + value;
        row.aligned256()[0].value = 300 + value;
    }

    SingleAlignmentRows rows{3};
    rows.append(source.slice(1, 2));
    ASSERT_EQ(rows.size(), 2u);
    rows.unchecked_append(std::as_const(source).slice(0, 1));
    ASSERT_EQ(rows.size(), 3u);
    for (std::uint32_t i{}; i < 3; ++i) {
        auto const row{rows.slice(i, 1)};
        auto const value{static_cast<std::int32_t>((i + 1) % 3)};
        EXPECT_EQ(row.bytes()[0], value + 1);
        EXPECT_EQ(row.odd().first()[0].bytes[2], 4);
        EXPECT_EQ(row.odd().second()[0].bytes[0], 5);
        EXPECT_EQ(row.aligned32()[0].value, 100 + value);
        expect_vector(row.nested().starts(), 10 + static_cast<float>(value));
        expect_vector(row.nested().ends(), 20 + static_cast<float>(value));
        EXPECT_EQ(row.aligned64()[0].value, 200 + value);
        EXPECT_EQ(row.aligned256()[0].value, 300 + value);
    }
}

TEST(Soa, AppendsCapturedRowsAcrossACommitmentBoundary) {
    SingleAlignmentRows rows{1'000};
    rows.reserve(1);
    auto const first{rows.unchecked_add_defaulted(rows.capacity())};
    ASSERT_EQ(first.size(), 245u);
    first.aligned256().front().value = 17;
    first.aligned256().back().value = 91;
    auto const source{std::as_const(rows).slice(243, 2)};

    rows.append(source);
    ASSERT_EQ(rows.size(), 247u);
    EXPECT_EQ(rows.capacity(), 501u);
    ASSERT_EQ(rows.aligned256().data(), first.aligned256().data());
    EXPECT_EQ(rows.aligned256().front().value, 17);
    EXPECT_EQ(source.aligned256()[1].value, 91);
    EXPECT_EQ(rows.aligned256()[245].value, 256);
    EXPECT_EQ(rows.aligned256()[246].value, 91);
}

TEST(Soa, IgnoresEmptyAppendsAndRejectsExceedingTheReservation) {
    Counts empty{0};
    empty.append(empty.view());
    empty.unchecked_append(empty.view());
    EXPECT_EQ(empty.size(), 0u);
    EXPECT_EQ(empty.capacity(), 0u);

    Counts rows{3};
    rows.reserve(2);
    rows.unchecked_add_defaulted(2).count()[1] = 42;
    rows.append(std::as_const(empty).view());
    rows.unchecked_append(rows.slice(2, 0));
    ASSERT_EQ(rows.size(), 2u);
    EXPECT_EQ(rows.count()[1], 42u);
    EXPECT_DEATH(rows.append(rows.view()), "Table reservation exceeded");
    rows.append(rows.slice(1, 1));
    ASSERT_EQ(rows.size(), rows.max_size());
    EXPECT_EQ(rows.count().back(), 42u);
}

TEST(Soa, SwapsEveryColumnAndReusesCommittedStorageAfterReset) {
    SingleRows rows{3};
    rows.reserve(3);
    for (std::int32_t i{}; i < 3; ++i) {
        auto const row{rows.unchecked_add_uninitialised()};
        row.values()[0] = i + 1;
        set_vector(row.positions(), static_cast<float>(i) + 10);
        set_vector(row.velocities(), static_cast<float>(i) + 20);
    }

    auto* const values{rows.values().data()};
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
    auto const reused{rows.unchecked_add_defaulted(3)};
    EXPECT_EQ(reused.values().data(), values);
    EXPECT_EQ(reused.values()[1], 0);
    EXPECT_EQ(reused.positions().zs()[2], 0.0f);
    EXPECT_EQ(reused.velocities().xs()[0], 0.0f);
}

TEST(Soa, TransfersOwnershipAndEmptiesTheSource) {
    static_assert(!std::is_copy_constructible_v<SingleRows>);
    static_assert(!std::is_copy_assignable_v<SingleRows>);
    static_assert(std::is_nothrow_move_constructible_v<SingleRows>);
    static_assert(std::is_nothrow_move_assignable_v<SingleRows>);

    SingleRows source{12};
    source.reserve(1);
    auto const added{source.unchecked_add_defaulted()};
    added.values()[0] = 8;
    set_vector(added.velocities(), 17);

    SingleRows moved{std::move(source)};
    EXPECT_EQ(source.size(), 0u);
    EXPECT_EQ(source.capacity(), 0u);
    EXPECT_EQ(source.max_size(), 0u);
    EXPECT_EQ(source.values().data(), nullptr);
    EXPECT_EQ(moved.values().data(), added.values().data());

    SingleRows destination{1};
    destination.reserve(1);
    destination.unchecked_add_defaulted();
    destination = std::move(moved);
    EXPECT_EQ(moved.size(), 0u);
    EXPECT_EQ(moved.capacity(), 0u);
    EXPECT_EQ(moved.max_size(), 0u);
    EXPECT_EQ(moved.velocities().zs().data(), nullptr);

    auto& alias{destination};
    destination = std::move(alias);
    ASSERT_EQ(destination.size(), 1u);
    EXPECT_EQ(destination.capacity(), 12u);
    EXPECT_EQ(destination.max_size(), 12u);
    EXPECT_EQ(destination.values()[0], 8);
    EXPECT_EQ(destination.velocities().zs().data(), added.velocities().zs().data());
    expect_vector(destination.velocities(), 17);
}

TEST(Soa, HandlesZeroAndExtremeRowLimits) {
    Counts empty{0};
    empty.reserve(0);
    EXPECT_EQ(empty.capacity(), 0u);
    EXPECT_EQ(empty.unchecked_add_defaulted(0).count().data(), nullptr);
    EXPECT_EQ(empty.unchecked_add_uninitialised(0).size(), 0u);
    EXPECT_DEATH(empty.reserve(1), "Table reservation exceeded");

    constexpr auto maximum{std::numeric_limits<std::uint32_t>::max()};
    Counts large{maximum};
    EXPECT_EQ(large.max_size(), maximum);
    EXPECT_EQ(large.capacity(), 0u);
    large.reserve(1);
    ASSERT_EQ(large.capacity(), 16'384u);
    large.unchecked_add_defaulted().count()[0] = maximum;
    EXPECT_EQ(large.count()[0], maximum);

    Counts exact{16'384};
    exact.reserve(exact.max_size());
    EXPECT_EQ(exact.capacity(), exact.max_size());

    Counts limited{16'387};
    limited.reserve(1);
    ASSERT_EQ(limited.capacity(), 16'384u);
    limited.reserve(16'385);
    ASSERT_EQ(limited.capacity(), limited.max_size());
    limited.unchecked_add_defaulted(limited.capacity());
    EXPECT_EQ(limited.size(), 16'387u);
    EXPECT_DEATH(limited.reserve(16'388), "Table reservation exceeded");
}
} // namespace ioj::soa_tests
