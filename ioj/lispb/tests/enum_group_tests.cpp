#include "test_context.h"
#include "test_utilities.h"

#include <gtest/gtest.h>

#include <format>

namespace lispb::cpp {
namespace {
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
