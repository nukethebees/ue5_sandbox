#include "test_context.h"
#include "test_utilities.h"
#include "text_expectations.h"

#include <gtest/gtest.h>

#include <format>
#include <string>

namespace lispb::cpp {
namespace {
TEST(EnumGroups, EmitsOneComparisonForUnsignedZeroBasedPrefixAndAcceptsMatchingExplicitValues) {
    TestContext ctx;
    auto const files{render_ok(ctx, analyze_ok(ctx, R"(
(enum Example
        :enum-array true (value First :value 0 :groups (actionable))
        (value Last :value 1 :groups (actionable)) (value Other :value 2))

(export-cpp (header "Test.h" Example))
)"))};
    EXPECT_NE(files.front().content.find("return value <= ::Example::Last;"), std::string::npos)
        << files.front().content;
}

TEST(EnumGroups, ContiguousRangesUseNumericEndpointsAndPreserveAliases) {
    TestContext ctx;
    auto const graph{analyze_ok(ctx, R"(
(enum Example :count Count :contiguous-groups (selected singleton)
          (value Upper :value 0 :groups (selected))
          (value First :value -2 :groups (selected))
          (value Alias :value -2 :groups (selected))
          (value Middle :value -1 :groups (selected))
          (value Only :value 8 :groups (singleton))
          (value Count :value 9 :groups (selected)))

(export-cpp (header "Test.h" (namespace ioj::nested Example)))
)")};
    auto const files{render_ok(ctx, graph)};
    auto const& content{files.front().content};
    EXPECT_NE(content.find("#include \"ioj/enumerator_range.h\""), std::string::npos);
    EXPECT_NE(content.find("EnumeratorRange<Example> example_selected_range{Example::First,"),
              std::string::npos)
        << content;
    EXPECT_NE(content.find("Example::Upper};"), std::string::npos);
    EXPECT_NE(content.find("example_singleton_range{Example::Only, Example::Only}"),
              std::string::npos);
}

TEST(EnumGroups, KeepsMembershipSeparateAcrossEnums) {
    TestContext ctx;
    auto const analyzed{analyze_ok(ctx, R"(
(enum Alpha :count Count :contiguous-groups (selected)
  (value High :value 1 :groups (selected extra))
  (value Low :value 0 :groups (selected))
  (value Alias :value 0 :groups (selected))
  (value Count :value 9 :groups (selected)))
(enum Empty (value None))
(enum Beta :contiguous-groups (selected)
  (value Only :value 5 :groups (selected)))
(export-cpp (header "Groups.h" (namespace example Alpha Empty Beta)))
)")};
    auto const files{render_ok(ctx, analyzed)};
    auto const& content{files.front().content};
    test_support::expect_contains_all(content,
                                      {R"(alpha_selected_values{
    Alpha::High,
    Alpha::Low,
    Alpha::Alias,
})",
                                       "alpha_extra_values{Alpha::High}",
                                       "alpha_selected_range{Alpha::Low, Alpha::High}",
                                       "return value <= Alpha::High || value == Alpha::Count;",
                                       "return value == Alpha::High;",
                                       "beta_selected_values{Beta::Only}",
                                       "beta_selected_range{Beta::Only, Beta::Only}",
                                       "return value == Beta::Only;"});
    EXPECT_FALSE(content.contains("is_selected(Empty"));
}

class InvalidEnumGroups : public testing::TestWithParam<char const*> {};
TEST_P(InvalidEnumGroups, RejectsInvalidDeclarations) {
    TestContext ctx;
    auto const source{
        std::format("(enum Example {}) (export-cpp (header \"Test.h\" Example))", GetParam())};
    auto const parsed{analyze_source(ctx, source)};
    EXPECT_FALSE(parsed && render_graph(ctx, *parsed));
}
INSTANTIATE_TEST_SUITE_P(
    Validation,
    InvalidEnumGroups,
    testing::Values(
        "(value One :groups A)",
        "(value One :groups (A A))",
        "(value One :groups (bad.name))",
        "(value One :value 0 :groups (A)) (value Two :value 0)",
        ":enum-array true (value One :value 2 :groups (A))",
        ":contiguous-groups A (value One :groups (A))",
        ":contiguous-groups (missing) (value One :groups (A))",
        ":contiguous-groups (A A) (value One :groups (A))",
        ":contiguous-groups (A) (value One :value 0 :groups (A)) (value Two :value 2 :groups (A))",
        ":contiguous-groups (A) (value One :groups (A)) (value Other) (value Two :groups (A))",
        ":contiguous-groups (A) (value One :value 0 :groups (A)) (value Other :value 0)",
        ":count Count :contiguous-groups (A) (value One) (value Count :groups (A))"));

}
}
