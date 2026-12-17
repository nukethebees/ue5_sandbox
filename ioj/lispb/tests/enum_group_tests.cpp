#include "test_context.h"
#include "test_utilities.h"

#include <lispb/schema/declarations/declarations.h>
#include <lispb/schema/type_graph.h>

#include <gtest/gtest.h>

#include <format>
#include <string>
#include <vector>

namespace lispb::cpp {
namespace {
auto names(TestContext const& ctx, TypeGraph const& graph) -> std::vector<std::string> {
    auto const type{*find_test_type(ctx.strings, graph, "Example")};
    auto const& declarations{ctx.declarations};
    std::vector<std::string> result;
    for (auto const value : declarations.items(declarations.enums.values[type.declaration()])) {
        result.emplace_back(ctx.strings.view(declarations.enumerators.name[value]));
    }
    return result;
}

TEST(EnumGroups, PreservesDeclarationOrderAndGroupMembership) {
    TestContext ctx;
    auto const manifest{parse_ok(ctx,
                                 R"(
(enum Example
            (value First :value -3 :groups (selected))
            (value Second :value 4) (value Third :value -2 :groups (selected)))

(export-cpp (header "Test.h" Example))
)")};
    auto const graph{resolve_ok(ctx, manifest)};
    EXPECT_EQ(names(ctx, graph), (std::vector<std::string>{"First", "Second", "Third"}));
    auto const files{render_ok(ctx, manifest, graph)};
    EXPECT_NE(files.front().content.find("is_selected"), std::string::npos);
    EXPECT_NE(files.front().content.find("example_selected_values"), std::string::npos);
    EXPECT_NE(files.front().content.find("Example::First"), std::string::npos);
}

TEST(EnumGroups, EmitsOneComparisonForUnsignedZeroBasedPrefixAndAcceptsMatchingExplicitValues) {
    TestContext ctx;
    auto const files{render_ok(ctx, parse_ok(ctx, R"(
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
    auto const manifest{parse_ok(ctx, R"(
(enum Example :count Count :contiguous-groups (selected singleton)
          (value Upper :value 0 :groups (selected))
          (value First :value -2 :groups (selected))
          (value Alias :value -2 :groups (selected))
          (value Middle :value -1 :groups (selected))
          (value Only :value 8 :groups (singleton))
          (value Count :value 9 :groups (selected)))

(export-cpp (header "Test.h" (namespace ioj::nested Example)))
)")};
    auto const files{render_ok(ctx, manifest)};
    auto const& content{files.front().content};
    EXPECT_NE(content.find("#include \"ioj/enumerator_range.h\""), std::string::npos);
    EXPECT_NE(content.find("EnumeratorRange<Example> example_selected_range{Example::First,"),
              std::string::npos)
        << content;
    EXPECT_NE(content.find("Example::Upper};"), std::string::npos);
    EXPECT_NE(content.find("example_singleton_range{Example::Only, Example::Only}"),
              std::string::npos);
}

class InvalidEnumGroups : public testing::TestWithParam<char const*> {};
TEST_P(InvalidEnumGroups, RejectsInvalidDeclarations) {
    TestContext ctx;
    auto const source{
        std::format("(enum Example {}) (export-cpp (header \"Test.h\" Example))", GetParam())};
    auto const parsed{parse_test_manifest(ctx, source)};
    EXPECT_FALSE(parsed && render_test_manifest(ctx, *parsed));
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
        ":contiguous-groups (A) (value One :value \"1 << 1\" :groups (A))",
        ":contiguous-groups (A) (value One :value 0 :groups (A)) (value Other :value \"1 << 2\")",
        ":contiguous-groups (A) (value One :value 0 :groups (A)) (value Other :value 0)",
        ":count Count :contiguous-groups (A) (value One) (value Count :groups (A))"));

}
}
