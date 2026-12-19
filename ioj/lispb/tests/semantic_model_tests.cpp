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
        lispb::cpp::analyze_source(invalid, R"((enum State (value First :value EXTERNAL)))"));
}

TEST(SemanticTypeGraph, PreservesDistinctExpressionsOfOneLogicalType) {
    TestContext ctx;
    auto const analyzed{cpp::analyze_ok(ctx, R"(
(record Example
    (member plain Real)
    (member fixed (type-ref Real :const true))
    (member ptr (type-ref Real :form pointer))
    (member ref (type-ref Real :form reference)))
(export-cpp (header "Example.h" Example))
)")};
    auto const files{cpp::render_ok(ctx, analyzed)};
    test_support::expect_contains_all(
        files.front().content,
        {"float plain;", "float const fixed;", "float* ptr;", "float& ref;"});
}

TEST(SemanticTypeGraph, RejectsDirectAndIndirectByValueRecordCycles) {
    for (auto const source : {
             R"(
(record Record (member self Record))

(export-cpp (header "Records.h" Record))
)",
             R"(
(record First (member second Second))
              (record Second (member first First))

(export-cpp (header "Records.h" First Second))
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
(record Node
            (member next (type-ref Node :form pointer)))

(export-cpp (header "Records.h" Node))
)"));
}

TEST(SemanticTypeGraph, ExternalSpellingCannotSupplyPackedWidth) {
    TestContext ctx;
    EXPECT_FALSE(cpp::analyze_source(ctx, R"(
(external-type Byte)
(export-cpp (map Byte "std::uint8_t"))
(packed-record Value (member byte Byte))
)"));
}

TEST(SemanticTypeGraph, RejectsSignedEnumProjectionInPackedRecord) {
    TestContext ctx;
    auto const analyzed{cpp::analyze_ok(ctx, R"(
(enum Kind :bit-width 8 (value First :value -1) (value Second))
        (packed-record Value (member kind Kind))

(export-cpp (header "Values.h" Kind Value))
)")};
    auto const output{cpp::lower_graph(ctx, analyzed)};
    ASSERT_FALSE(output);
    EXPECT_EQ(ctx.diagnostics.kind(output.error()),
              DiagnosticKind::packed_enum_members_require_an_unsigned_encoding);
}

TEST(SemanticTypeGraph, RejectsDuplicateDeclaredIdentities) {
    TestContext ctx;
    auto const analyzed{
        cpp::analyze_source(ctx, R"((enum Run-Mode (value Value)) (enum Run_Mode (value Value)))")};
    ASSERT_FALSE(analyzed);
    EXPECT_EQ(ctx.diagnostics.kind(analyzed.error()), DiagnosticKind::duplicate_binding);
}
TEST(SemanticTypeGraph, RejectsInvalidTypeReferences) {
    for (auto source : {"(record Mode (member value missing))",
                        "(record Mode (member value @U32))",
                        "(define size 4) (record Mode (member value size))",
                        R"((record Mode (member value "U32")))",
                        "(table Values (column items ExternalValue))",
                        R"((export-cpp (map Missing "Native")))"}) {
        TestContext ctx;
        EXPECT_FALSE(cpp::analyze_source(ctx, source)) << source;
    }
}

} // namespace
} // namespace lispb
