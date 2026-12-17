#include "test_utilities.h"

#include <lispb/compiler.h>
#include <lispb/schema/enum_domains.h>

#include <gtest/gtest.h>

#include <format>
#include <string>
#include <vector>

namespace lispb::cpp {
namespace {
auto names(Compiler const& ctx, schema::TypeGraph const& graph) -> std::vector<std::string> {
    auto const type{*find_test_type(graph, "test", "Example")};
    auto const& domains{graph.enum_domains()};
    auto const& declarations{ctx.declarations()};
    std::vector<std::string> result;
    for (auto const value : domains.values(domains.find(graph.source_declaration(type)))) {
        result.emplace_back(ctx.strings().view(declarations.enumerators.name[value]));
    }
    return result;
}

TEST(EnumGroups, PreservesDeclarationOrderAndGroupMembership) {
    Compiler ctx;
    auto const manifest{parse_test_manifest(ctx,
                                            R"(
          (schema test :header "Test.h" (enum Example
            (value First :value -3 :groups (selected))
            (value Second :value 4) (value Third :value -2 :groups (selected))
            (projections (cpp)))))")};
    auto const graph{schema::resolve_type_graph(manifest)};
    EXPECT_EQ(names(ctx, graph), (std::vector<std::string>{"First", "Second", "Third"}));
    auto const files{render_test_manifest(ctx, manifest)};
    EXPECT_NE(files.front().content.find("is_selected"), std::string::npos);
    EXPECT_NE(files.front().content.find("example_selected_values"), std::string::npos);
    EXPECT_NE(files.front().content.find("Example::First"), std::string::npos);
}

TEST(EnumGroups, EmitsOneComparisonForUnsignedZeroBasedPrefixAndAcceptsMatchingExplicitValues) {
    Compiler ctx;
    auto const files{render_test_manifest(ctx, parse_test_manifest(ctx, R"(
      (schema test :header "Test.h" (enum Example
        :enum-array true (value First :value 0 :groups (actionable))
        (value Last :value 1 :groups (actionable)) (value Other :value 2) (projections (cpp)))))"))};
    EXPECT_NE(files.front().content.find("return value <= ::Example::Last;"), std::string::npos)
        << files.front().content;
}

TEST(EnumGroups, ContiguousRangesUseNumericEndpointsAndPreserveAliases) {
    Compiler ctx;
    auto const manifest{parse_test_manifest(ctx, R"(
      (schema test :header "Test.h" :namespace ioj::nested
        (enum Example :count Count :contiguous-groups (selected singleton)
          (value Upper :value 0 :groups (selected))
          (value First :value -2 :groups (selected))
          (value Alias :value -2 :groups (selected))
          (value Middle :value -1 :groups (selected))
          (value Only :value 8 :groups (singleton))
          (value Count :value 9 :groups (selected))
          (projections (cpp)))))")};
    auto const files{render_test_manifest(ctx, manifest)};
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
    Compiler ctx;
    auto const source{std::format(
        "(schema test :header \"Test.h\" (enum Example {} (projections (cpp))))", GetParam())};
    EXPECT_THROW(static_cast<void>(render_test_manifest(ctx, parse_test_manifest(ctx, source))),
                 std::exception);
}
INSTANTIATE_TEST_SUITE_P(
    Validation,
    InvalidEnumGroups,
    testing::Values(
        "(value One :groups A)",
        "(value One :groups (A A))",
        "(value One :groups (bad-name))",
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
