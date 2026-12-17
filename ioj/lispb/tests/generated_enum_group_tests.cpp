#include "GroupedEnums.h"
#include "ReadableRecords.h"
#include <ioj/enum_array.h>
#include <ioj/enum_range_array.h>
#include <ioj/enum_strings.h>
#include <ioj/enum_traits.h>

#include <gtest/gtest.h>

#include <array>
#include <concepts>
#include <cstdint>
#include <utility>

namespace codegen_compile_fixture::groups {
static_assert(std::same_as<decltype(std::declval<KeyedFields&>().get<Action::Kill>()), float&>);
static_assert(
    std::same_as<decltype(std::declval<KeyedFields const&>().get(Sparse::Negative)), int const&>);
static_assert(std::same_as<decltype(std::declval<KeyedFields&&>().get<Action::Move>()), bool&&>);
static_assert(
    std::same_as<decltype(std::declval<KeyedFields const&&>().get(Sparse::Negative)), int const&&>);
static_assert(std::same_as<decltype(std::declval<KeyedBits&>().get<Action::Move>()), bool>);
static_assert([] {
    KeyedBits bits{};
    bits.set<Sparse::Positive>(std::array{true, false});
    return bits.get<Sparse::Positive>() == std::array{true, false};
}());
TEST(EnumAccessors, RuntimeKeysPreserveReferencesAndPackedNeighbors) {
    KeyedFields fields{};
    auto key{Sparse::Negative};
    fields.set(key, 21);
    fields.get(key) *= 2;
    EXPECT_EQ(fields.count, 42);
    static_assert(std::to_underlying(Overlap::Two) == std::to_underlying(Action::Move));
    fields.set<Overlap::Two>(true);
    EXPECT_FALSE(fields.get<Action::Move>());
    EXPECT_TRUE(fields.get(Overlap::Two));
    fields.set<Action::Kill>(1.5f);
    EXPECT_EQ(fields.weight, 1.5f);
    KeyedBits bits{};
    bits.set(Action::Kill, true);
    bits.set<Action::Move>(true);
    EXPECT_EQ(bits.raw_value(), 9u);
    bits.set(Action::Move, false);
    EXPECT_TRUE(bits.get<Action::Kill>());
    EXPECT_EQ(bits.raw_value(), 8u);
    bits.set(Sparse::Positive, std::array{false, true});
    EXPECT_EQ(bits.get<Sparse::Positive>(), (std::array{false, true}));
    EXPECT_EQ(bits.raw_value(), 40u);
}
static_assert(is_actionable(Action::Kill));
static_assert(!is_actionable(Action::Timer));
static_assert(noexcept(is_actionable(Action::Kill)));
static_assert(sizeof(Action) == sizeof(std::uint8_t));
static_assert(cycle_next(Overlap::One) == Overlap::Two);
static_assert(cycle_next(Overlap::Six) == Overlap::One);
static_assert(noexcept(cycle_next(Overlap::One)));
static_assert(action_actionable_values == std::array{Action::Kill, Action::Move, Action::Kills});
static_assert(sparse_selected_values ==
              std::array{Sparse::Positive, Sparse::Negative, Sparse::Next, Sparse::Alias});
static_assert(symbolic_selected_values == std::array{Symbolic::One});
static_assert(action_actionable_range.first() == Action::Kill);
static_assert(action_actionable_range.last() == Action::Kills);
static_assert(signed_range_selected_range.first() == SignedRange::Negative);
static_assert(signed_range_selected_range.last() == SignedRange::Zero);
static_assert(signed_range_singleton_range.first() == SignedRange::Only);
static_assert(signed_range_singleton_range.last() == SignedRange::Only);
static_assert(ioj::EnumRangeArray<int, signed_range_selected_range>::size() == 3);
static_assert(ioj::EnumRangeArray<int, action_actionable_range>::size() == 3);

TEST(GeneratedEnumGroups, MatchesAuthoredMembershipForEveryEnumerator) {
    using E = Overlap;
    static_assert(overlap_a_values == std::array{E::One, E::Two, E::Three, E::Six});
    static_assert(overlap_b_values == std::array{E::One, E::Three, E::Four});
    static_assert(overlap_c_values == std::array{E::Two, E::Three, E::Five});
    for (auto const value : ioj::EnumTraits<E>::values) {
        EXPECT_EQ(is_a(value),
                  value == E::One || value == E::Two || value == E::Three || value == E::Six);
        EXPECT_EQ(is_b(value), value == E::One || value == E::Three || value == E::Four);
        EXPECT_EQ(is_c(value), value == E::Two || value == E::Three || value == E::Five);
    }
    EXPECT_FALSE(is_a(static_cast<E>(255)));
    EXPECT_FALSE(is_b(static_cast<E>(255)));
    EXPECT_FALSE(is_c(static_cast<E>(255)));
}

TEST(GeneratedEnumGroups, OrderedHelpersAndPackedFieldsAgreeForEveryEnumerator) {
    ioj::EnumArray<int, Action> counts;
    for (auto const value : ioj::EnumTraits<Action>::values) {
        EXPECT_EQ(is_actionable(value),
                  value == Action::Kill || value == Action::Move || value == Action::Kills);
        counts[value] = static_cast<int>(std::to_underlying(value)) + 1;
        EXPECT_EQ(counts[value], static_cast<int>(std::to_underlying(value)) + 1);
        EXPECT_EQ(ActionHandle{value}.kind(), value);
        EXPECT_TRUE(ActionHandle{value}.is_valid());
        EXPECT_EQ(try_parse_serialized_action(ioj::to_serialized_string(value)), value);
    }
    EXPECT_EQ(ioj::enum_count<Action>(), 5U);
    EXPECT_EQ(ioj::to_string(Action::Kill), "Kill");
    EXPECT_EQ(ioj::to_serialized_string(Action::Move), "move");
    EXPECT_FALSE(is_actionable(static_cast<Action>(255)));
}

TEST(GeneratedEnumGroups, SparseSignedRangesDoNotAcceptHolesOrValuesOutsideTheEnum) {
    for (int value{-128}; value <= 127; ++value) {
        EXPECT_EQ(is_selected(static_cast<Sparse>(value)),
                  value == -3 || value == -2 || value == 5);
    }
    EXPECT_TRUE(is_selected(Sparse::Alias));
}

TEST(GeneratedEnumGroups, FragmentedAndSymbolicMembershipMatchEveryValue) {
    for (unsigned value{}; value < 256; ++value) {
        EXPECT_EQ(is_selected(static_cast<Fragmented>(value)), value < 10 && value % 2 == 0);
        EXPECT_EQ(is_selected(static_cast<Symbolic>(value)), value == 2);
    }
}
}
