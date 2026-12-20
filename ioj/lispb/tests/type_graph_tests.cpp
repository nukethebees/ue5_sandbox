#include "test_context.h"
#include "test_utilities.h"
#include "text_expectations.h"

#include <lispb/diagnostics.h>

#include <gtest/gtest.h>

#include <format>
#include <string>

namespace lispb {
namespace {

TEST(SemanticTypeGraph, RejectsOpaqueEnumInitializer) {
    TestContext invalid;
    EXPECT_FALSE(
        lispb::cpp::analyze_source(invalid, R"((enum state (value first :value external)))"));
}

TEST(SemanticTypeGraph, PreservesDistinctExpressionsOfOneLogicalType) {
    TestContext ctx;
    auto const analyzed{cpp::analyze_ok(ctx, R"(
(record example
    (member plain real)
    (member fixed (type-ref real :const true))
    (member ptr (type-ref real :form pointer))
    (member ref (type-ref real :form reference)))
(export-cpp (header "Example.h" example))
)")};
    auto const files{cpp::render_ok(ctx, analyzed)};
    test_support::expect_contains_all(
        files.front().content,
        {"float plain;", "float const fixed;", "float* ptr;", "float& ref;"});
}

TEST(SemanticTypeGraph, RejectsDirectAndIndirectByValueRecordCycles) {
    for (auto const source : {
             R"(
(record record (member self record))

(export-cpp (header "Records.h" record))
)",
             R"(
(record first (member second second))
              (record second (member first first))

(export-cpp (header "Records.h" first second))
)",
         }) {
        SCOPED_TRACE(source);
        TestContext ctx;
        EXPECT_FALSE(lispb::cpp::analyze_source(ctx, source));
    }
}

TEST(SemanticTypeGraph, PointerSelfReferenceIsNotByValueRecursion) {
    TestContext ctx;
    EXPECT_TRUE(lispb::cpp::analyze_source(ctx, R"(
(record node
            (member next (type-ref node :form pointer)))

(export-cpp (header "Records.h" node))
)"));
}

TEST(SemanticTypeGraph, RejectsSignedEnumProjectionInPackedRecord) {
    TestContext ctx;
    auto const analyzed{cpp::analyze_ok(ctx, R"(
(enum kind :bit-width 8 (value first :value -1) (value second))
        (packed-record value (member kind kind))

(export-cpp (header "Values.h" kind value))
)")};
    auto const output{cpp::lower_graph(ctx, analyzed)};
    ASSERT_FALSE(output);
    EXPECT_EQ(ctx.diagnostics.kind(output.error()),
              DiagnosticKind::PackedEnumMembersRequireAnUnsignedEncoding);
}

TEST(SemanticTypeGraph, RejectsDuplicateDeclaredIdentities) {
    TestContext ctx;
    auto const analyzed{
        cpp::analyze_source(ctx, R"((enum run-mode (value value)) (enum run-mode (value value)))")};
    ASSERT_FALSE(analyzed);
    EXPECT_EQ(ctx.diagnostics.kind(analyzed.error()), DiagnosticKind::DuplicateBinding);
}
TEST(SemanticTypeGraph, RejectsInvalidTypeReferences) {
    for (auto source : {"(record mode (member value missing))",
                        "(record mode (member value @u32))",
                        "(define size 4) (record mode (member value size))",
                        R"((record mode (member value "U32")))",
                        "(table values (column items external-value))",
                        R"((export-cpp (map missing "Native")))"}) {
        TestContext ctx;
        EXPECT_FALSE(cpp::analyze_source(ctx, source)) << source;
    }
}

} // namespace
} // namespace lispb
