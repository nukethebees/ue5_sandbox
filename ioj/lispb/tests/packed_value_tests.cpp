#include "test_context.h"
#include "test_utilities.h"

#include <lispb/language_keyword.h>
#include <lispb/type_graph.h>

#include <gtest/gtest.h>

namespace lispb::cpp {
namespace {

TEST(TaggedUnion, ResolvesOwnedEnumSparseCasesAndNestedLogicalExtent) {
    TestContext ctx;
    auto const analyzed{analyze_ok(ctx, R"(
(integer-scalar Index :bit-width 9)
        (tagged-union Choice
          (tag Operation :helpers (to-serialized-string))
          (case First Index :value 1 :serialized-name "first")
          (case Second Index :value 5 :serialized-name "second")
          (case Empty :value 7 :serialized-name "empty"))
        (packed-record Pair (member left Choice) (member right Choice))

(export-cpp (header "Values.h" Choice Pair))
)")};

    auto const choice{*find_test_type(ctx.strings, analyzed.graph, "Choice")};
    auto const tag{*find_test_type(ctx.strings, analyzed.graph, "Operation")};
    EXPECT_EQ(choice.kind(), LanguageKeyword::tagged_union);
    EXPECT_EQ(tag.kind(), LanguageKeyword::enum_);
    EXPECT_EQ(analyzed.graph.bit_width(tag), 3U);
    EXPECT_EQ(analyzed.graph.bit_width(choice), 12U);
    EXPECT_EQ(storage_bits(analyzed.graph.bit_width(choice)), 16U);
    auto const pair{*find_test_type(ctx.strings, analyzed.graph, "Pair")};
    EXPECT_EQ(analyzed.graph.bit_width(pair), 24U);
}

TEST(TaggedUnion, EmptyCaseNeedsOnlyAnInferredOneBitTag) {
    TestContext ctx;
    auto const analyzed{analyze_ok(ctx, R"((tagged-union Action (tag ActionKind) (case Idle)))")};
    auto const action{*find_test_type(ctx.strings, analyzed.graph, "Action")};
    EXPECT_TRUE(find_test_type(ctx.strings, analyzed.graph, "ActionKind"));
    EXPECT_EQ(analyzed.graph.bit_width(action), 1U);
    EXPECT_EQ(storage_bits(analyzed.graph.bit_width(action)), 8U);
}

class InvalidPackedRecord : public testing::TestWithParam<char const*> {};

TEST_P(InvalidPackedRecord, RejectsInvalidSchemaBeforeEmission) {
    TestContext ctx;
    auto const parsed{analyze_source(ctx, GetParam())};
    EXPECT_FALSE(parsed && render_graph(ctx, *parsed));
}

INSTANTIATE_TEST_SUITE_P(
    UnifiedValidation,
    InvalidPackedRecord,
    testing::Values(
        R"(
(integer-scalar Byte :bit-width 8)
      (packed-record R (member value Byte :kind unsigned))

(export-cpp (header "M.h" R))
)",
        R"(
(packed-value R :storage U32
      (field value std::uint32_t :bits 32))

(export-cpp (header "M.h" R))
)",
        R"(
(tagged-union R :discriminant std::uint8_t
      (tag RKind)
      (alternative value std::uint32_t :tag Value))
)",
        R"((tagged-union R (tag RKind) (case A :value 1) (case B :value 1)))",
        R"((tagged-union R (tag RKind) (case A :value -1)))",
        R"((tagged-union R (tag RKind) (case A :value "unknown")))",
        R"((tagged-union R (tag RKind) (case A U64)))",
        R"((tagged-union R (tag RKind) (case A R)))",
        R"((tagged-union R (tag RKind) (case A)) (record RKind) (export-cpp (header "R.h" R RKind)))",
        R"((tagged-union R :bits 16 (tag RKind) (case A U8)))",
        R"(
(tagged-union R (tag RKind) (case Switch U8))

(export-cpp (header "M.h" R))
)",
        R"(
(integer-scalar Byte :bit-width 8)
      (packed-record R :bits 7 (member value Byte))

(export-cpp (header "M.h" R))
)",
        R"(
(integer-scalar Wide :bit-width 64)
      (packed-record R (member first Wide) (member second Wide))

(export-cpp (header "M.h" R))
)",
        R"(
(packed-record R (member value String))

(export-cpp (header "M.h" R))
)",
        R"(
(packed-record R (member value Missing))

(export-cpp (header "M.h" R))
)",
        R"(
(integer-scalar Byte :bit-width 8)
      (packed-record R (member raw_value Byte))

(export-cpp (header "M.h" R))
)",
        R"(
(integer-scalar Byte :bit-width 8)
      (packed-record R (member from_canonical_raw Byte))

(export-cpp (header "M.h" R))
)",
        R"(
(integer-scalar Byte :bit-width 8) (record Nested (member b Byte))
      (packed-record R (member a Nested) (member a_b Byte))

(export-cpp (header "M.h" R))
)",
        R"(
(packed-record R (member self R))

(export-cpp (header "M.h" R))
)"));

} // namespace
} // namespace lispb::cpp
