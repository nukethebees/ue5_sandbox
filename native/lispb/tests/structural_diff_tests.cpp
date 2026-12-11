#include <ioj/aggregate_fields.h>
#include <ioj/structural_diff.h>
#include <ioj/testing/structural_diff.h>

#include <gtest/gtest.h>
#include <NestedSettings.h>
#include <ReadableRecords.h>
#include <Records.h>

#include <array>
#include <concepts>
#include <limits>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace lispb::tests {
using namespace codegen_compile_fixture;
using ioj::DiffContext;
using ioj::DiffReport;

static_assert(std::same_as<decltype(ioj::aggregate_field<0>(std::declval<ApiPair&>())), float&>);
static_assert(std::same_as<decltype(ioj::aggregate_field<2>(std::declval<ReadableRecord const&>())),
                           std::array<float, 3> const&>);
static_assert(EmptySettings::member_names.empty());
static_assert(WeaponSettings::member_names[1] == "turn_rate");
static_assert(WeaponSettings::member_names[2] == "asset_distance");

TEST(StructuralDiff, UsesDeclaredMemberNamesAndHandlesEmptyRecords) {
    ApiPair const pair{1.f, 2.f};
    DiffReport result;
    result.diff("empty", EmptySettings{}, EmptySettings{});
    result.diff("pair", pair, pair);
    EXPECT_TRUE(result.empty()) << result.message();

    FormerVisitorNames expected{1, 2};
    auto actual{expected};
    actual.count = 3;
    actual.field_name = 4;
    result.diff("names", expected, actual);
    EXPECT_EQ(
        result.differences,
        (std::vector<ioj::Difference>{{"names.count", "1", "3"}, {"names.field_name", "2", "4"}}));
}

TEST(StructuralDiff, GoogleTestPredicateRetainsExpressionsAndNestedDifferences) {
    ActorSettings expected;
    auto actual{expected};
    EXPECT_PRED_FORMAT2(ioj::testing::structurally_equal, expected, actual);
    actual.weapon.damage = 17;
    auto const failure{ioj::testing::structurally_equal("expected", "actual", expected, actual)};
    EXPECT_FALSE(failure);
    EXPECT_EQ(
        std::string_view{failure.message()},
        "Comparing actual with expected:\nactual.weapon.damage\n  Expected: 5\n  Actual:   17\n");
}

TEST(StructuralDiff, ReportsDeepRecordsSequencesAndPresenceWithoutLosingSiblingPaths) {
    std::vector<SettingsTarget> expected(2);
    auto actual{expected};
    actual[1].first.weapon.damage = 10;
    actual[1].first.optional_limit.reset();
    actual[1].second.weapon.turn_rate = 9.f;
    actual.emplace_back();
    DiffReport result;
    result.diff("fighters", expected, actual);
    result.diff("next", 1, 2);
    EXPECT_EQ(
        result.differences,
        (std::vector<ioj::Difference>{{"fighters.size", "2", "3"},
                                      {"fighters[1].first.weapon.damage", "5", "10"},
                                      {"fighters[1].first.optional_limit", "present", "absent"},
                                      {"fighters[1].second.weapon.turn_rate", "2", "9"},
                                      {"next", "1", "2"}}));
}

TEST(StructuralDiff, DescendsThroughConstrainedRecordsArraysAndOptionalValues) {
    RangeSettings expected;
    RangeSettings actual{.range = *Range::try_make({1, 9})};
    DiffReport result;
    result.diff("range", std::optional{expected}, std::optional{actual});
    result.diff("array", std::array{1, 2}, std::array{1, 3});
    result.diff("bits", std::vector<bool>{true}, std::vector<bool>{false});
    int const first[]{1, 2};
    int const second[]{1, 3, 4};
    result.diff("span", std::span<int const>{first}, std::span<int const>{second});
    result.diff("text", std::string{"ab"}, std::string{"ac"});
    EXPECT_EQ(result.differences,
              (std::vector<ioj::Difference>{{"range.range.minimum", "0", "1"},
                                            {"range.range.maximum", "10", "9"},
                                            {"array[1]", "2", "3"},
                                            {"bits[0]", "true", "false"},
                                            {"span.size", "2", "3"},
                                            {"span[1]", "2", "3"},
                                            {"text", "ab", "ac"}}));
}

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-bool-member"
#endif
struct CustomComparison {
    int value;
    bool fail{};
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif

void diff_members(CustomComparison const& expected,
                  CustomComparison const& actual,
                  DiffContext& ctx) {
    ctx.diff("value", expected.value, actual.value);
    if (actual.fail) {
        throw std::runtime_error{"custom comparison failed"};
    }
}

TEST(StructuralDiff, RestoresPathsAfterCustomComparisonsThrowAndOwnsDiagnosticStrings) {
    DiffReport result;
    DiffContext ctx{result};
    {
        std::string name{"temporary"};
        EXPECT_THROW(
            ctx.diff(std::string_view{name}, CustomComparison{1}, CustomComparison{2, true}),
            std::runtime_error);
    }
    ctx.diff("sibling", 3, 4);
    EXPECT_EQ(
        result.message(),
        "temporary.value\n  Expected: 1\n  Actual:   2\nsibling\n  Expected: 3\n  Actual:   4\n");
}

struct Opaque {
    auto operator==(Opaque const&) const -> bool = default;

    int value;
};

TEST(StructuralDiff, UsesExactLeafSemanticsAndBoundsDiagnosticStorage) {
    DiffReport result{.limit = 5};
    result.diff("opaque", Opaque{1}, Opaque{2});
    result.diff(
        "nan", std::numeric_limits<double>::quiet_NaN(), std::numeric_limits<double>::quiet_NaN());
    result.diff("infinity",
                std::numeric_limits<double>::infinity(),
                std::numeric_limits<double>::infinity());
    result.diff("zero", -0.0, 0.0);
    result.diff("enum", ReaderEnum::Mixed, static_cast<ReaderEnum>(1));
    int first{};
    int second{};
    result.diff("pointer", &first, &second);
    result.diff("null", static_cast<char const*>(nullptr), static_cast<char const*>("text"));
    result.diff("limited", std::array{1, 2}, std::array{3, 4});
    ASSERT_EQ(result.differences.size(), 5u);
    EXPECT_EQ(result.differences[0].expected, "<unformattable value>");
    EXPECT_EQ(result.differences[1].path, "nan");
    EXPECT_EQ(result.differences[2].actual, "1");
    EXPECT_NE(result.differences[3].expected, result.differences[3].actual);
    EXPECT_EQ(result.omitted, 2u);
    EXPECT_TRUE(result.message().ends_with("2 further differences omitted\n"));
}
}
