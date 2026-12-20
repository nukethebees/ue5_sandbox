#include "test_context.h"
#include "test_utilities.h"

#include <lispb/diagnostics.h>
#include <lispb/language_keyword.h>
#include <lispb/type_graph.h>

#include <gtest/gtest.h>

namespace lispb::cpp {
namespace {

TEST(TaggedUnion, ResolvesOwnedEnumSparseCasesAndNestedLogicalExtent) {
    TestContext ctx;
    auto const analyzed{analyze_ok(ctx, R"(
(integer-scalar index :bit-width 9)
        (tagged-union choice
          (tag operation :helpers (to-serialized-string))
          (case first index :value 1 :serialized-name "first")
          (case second index :value 5 :serialized-name "second")
          (case empty :value 7 :serialized-name "empty"))
        (packed-record pair (member left choice) (member right choice))

(export-cpp (header "Values.h" choice pair))
)")};

    auto const choice{*find_test_type(ctx.strings, analyzed.graph, "choice")};
    auto const tag{*find_test_type(ctx.strings, analyzed.graph, "operation")};
    EXPECT_EQ(choice.kind(), LanguageKeyword::TaggedUnion);
    EXPECT_EQ(tag.kind(), LanguageKeyword::Enum);
    EXPECT_EQ(analyzed.graph.bit_width(tag), 3U);
    EXPECT_EQ(analyzed.graph.bit_width(choice), 12U);
    EXPECT_EQ(storage_bits(analyzed.graph.bit_width(choice)), 16U);
    auto const pair{*find_test_type(ctx.strings, analyzed.graph, "pair")};
    EXPECT_EQ(analyzed.graph.bit_width(pair), 24U);
}

TEST(TaggedUnion, EmptyCaseNeedsOnlyAnInferredOneBitTag) {
    TestContext ctx;
    auto const analyzed{analyze_ok(ctx, R"((tagged-union action (tag action-kind) (case idle)))")};
    auto const action{*find_test_type(ctx.strings, analyzed.graph, "action")};
    EXPECT_TRUE(find_test_type(ctx.strings, analyzed.graph, "action-kind"));
    EXPECT_EQ(analyzed.graph.bit_width(action), 1U);
    EXPECT_EQ(storage_bits(analyzed.graph.bit_width(action)), 8U);
}

TEST(PackedRecord, RendersFieldNamedAfterOmittedFullWidthValidator) {
    TestContext ctx;
    auto const analyzed{analyze_ok(ctx, R"(
(packed-record counts (member count u8) (member is-valid-count bool))
(export-cpp (header "Counts.h" counts))
)")};

    EXPECT_EQ(render_ok(ctx, analyzed).paths.size(), 1U);
}

TEST(TaggedUnion, RejectsUnexportedSignedEnumInPayloadRecord) {
    TestContext ctx;
    auto const analyzed{analyze_ok(ctx, R"(
(enum direction (value reverse :value -1) (value forward :value 1))
(packed-record payload (member direction direction))
(tagged-union action (tag action-kind) (case move payload))
(export-cpp (header "Action.h" action))
)")};

    auto const output{lower_graph(ctx, analyzed)};
    ASSERT_FALSE(output);
    EXPECT_EQ(ctx.diagnostics.kind(output.error()),
              DiagnosticKind::PackedEnumMembersRequireAnUnsignedEncoding);
}

TEST(PackedRecord, RejectsInvalidValueBeyondEightBitStorage) {
    TestContext ctx;
    auto const analyzed{analyze_ok(ctx, R"(
(packed-record counts :invalid-value 256 (member count u8))
(export-cpp (header "Counts.h" counts))
)")};

    auto const output{check_export(ctx, analyzed)};
    ASSERT_FALSE(output);
    EXPECT_EQ(ctx.diagnostics.kind(output.error()),
              DiagnosticKind::InvalidValueExceedsTheOwningStorage);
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
(integer-scalar byte :bit-width 8)
      (packed-record r (member value byte :kind unsigned))

(export-cpp (header "M.h" r))
)",
        R"(
(packed-value r :storage u32
      (field value std::uint32_t :bits 32))

(export-cpp (header "M.h" r))
)",
        R"(
(tagged-union r :discriminant std::uint8_t
      (tag r-kind)
      (alternative value std::uint32_t :tag value))
)",
        R"((tagged-union r (tag r-kind) (case a :value 1) (case b :value 1)))",
        R"((tagged-union r (tag r-kind) (case a :value -1)))",
        R"((tagged-union r (tag r-kind) (case a :value "unknown")))",
        R"((tagged-union r (tag r-kind) (case a u64)))",
        R"((tagged-union r (tag r-kind) (case a r)))",
        R"((tagged-union r (tag r-kind) (case a)) (record r-kind) (export-cpp (header "R.h" r r-kind)))",
        R"((tagged-union r :bits 16 (tag r-kind) (case a u8)))",
        R"(
(integer-scalar byte :bit-width 8)
      (packed-record r :bits 7 (member value byte))

(export-cpp (header "M.h" r))
)",
        R"(
(integer-scalar wide :bit-width 64)
      (packed-record r (member first wide) (member second wide))

(export-cpp (header "M.h" r))
)",
        R"(
(packed-record r (member value missing))

(export-cpp (header "M.h" r))
)",
        R"(
(packed-record r (member self r))

(export-cpp (header "M.h" r))
)"));

} // namespace
} // namespace lispb::cpp
