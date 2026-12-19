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
        std::format("(enum example {}) (export-cpp (header \"Test.h\" example))", GetParam())};
    auto const parsed{analyze_source(ctx, source)};
    EXPECT_FALSE(parsed && render_graph(ctx, *parsed));
}
INSTANTIATE_TEST_SUITE_P(
    Validation,
    InvalidEnumGroups,
    testing::Values(
        "(value one :groups a)",
        "(value one :groups (a a))",
        "(value one :groups (bad.name))",
        "(value one :value 0 :groups (a)) (value two :value 0)",
        ":enum-array true (value one :value 2 :groups (a))",
        ":contiguous-groups a (value one :groups (a))",
        ":contiguous-groups (missing) (value one :groups (a))",
        ":contiguous-groups (a a) (value one :groups (a))",
        ":contiguous-groups (a) (value one :value 0 :groups (a)) (value two :value 2 :groups (a))",
        ":contiguous-groups (a) (value one :groups (a)) (value other) (value two :groups (a))",
        ":contiguous-groups (a) (value one :value 0 :groups (a)) (value other :value 0)"));

}
}
