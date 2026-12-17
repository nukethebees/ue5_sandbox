#include "test_context.h"
#include "test_utilities.h"
#include "text_expectations.h"
#include <ioj/require.h>

#include <lispb/schema/bit_layout.h>
#include <lispb/schema/type_graph.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <string>
#include <string_view>

namespace lispb::cpp {
using lispb::test_support::expect_contains_all;
using lispb::test_support::expect_contains_none;
namespace {

auto placement(schema::BitLayout const& layout, std::string_view path)
    -> schema::BitPlacement const& {
    auto const found{std::ranges::find(layout.placements, path, &schema::BitPlacement::path)};
    EXPECT_NE(found, layout.placements.end());
    ioj::require(found != layout.placements.end(), "Missing bit placement");
    return *found;
}

TEST(PackedRecord, NestedLayoutIsIndependentOfCppStorage) {
    TestContext ctx;
    auto const graph{schema::resolve_type_graph(ctx.diagnostics,
                                                parse_test_manifest(ctx, R"(
      (schema values :header "Values.h"
        (integer-scalar Index :bit-width 24)
        (integer-scalar Kind :bit-width 8)
        (packed-record EntityId :bits 33
          (member index @Index) (member kind @Kind)
          (projections (cpp)))
        (packed-record Owner :bits 64
          (member prefix @Kind) (member target @EntityId)
          (projections (cpp))))
    )")
                                                    .value())
                         .value()};
    auto const& child{graph.bit_layout(*find_test_type(graph, "values", "EntityId"))};
    auto const& layout{graph.bit_layout(*find_test_type(graph, "values", "Owner"))};
    EXPECT_EQ(child.encoded_bits, 33U);
    EXPECT_EQ(child.storage_bits, 64U);
    EXPECT_EQ(layout.encoded_bits, 64U);
    EXPECT_EQ(placement(layout, "target").offset, 8U);
    EXPECT_EQ(placement(layout, "target").bits, 33U);
    EXPECT_EQ(placement(layout, "target_index").offset, 8U);
    EXPECT_EQ(placement(layout, "target_kind").offset, 32U);
}

TEST(PackedRecord, LogicalRecordsAndArraysHaveFlatConstantOffsets) {
    TestContext ctx;
    auto manifest{parse_test_manifest(ctx, R"(
      (schema values :header "Values.h"
        (integer-scalar Byte :bit-width 8)
        (record Sample (member value @Byte))
        (packed-record Samples
          (member samples @Sample :count 3) (projections (cpp))))
    )")
                      .value()};
    auto const graph{schema::resolve_type_graph(ctx.diagnostics, manifest).value()};
    auto const& layout{graph.bit_layout(*find_test_type(graph, "values", "Samples"))};
    EXPECT_EQ(layout.encoded_bits, 24U);
    EXPECT_EQ(placement(layout, "samples_0_value").offset, 0U);
    EXPECT_EQ(placement(layout, "samples_1_value").offset, 8U);
    EXPECT_EQ(placement(layout, "samples_2_value").offset, 16U);
    auto const files{render_test_manifest(ctx, manifest).value()};
    ASSERT_EQ(files.size(), 1U);
    EXPECT_FALSE(files.front().content.contains("struct Sample\n"));
    EXPECT_TRUE(files.front().content.contains("samples_2_value()"));

    for (auto const name_space : {"ioj", "ioj::packed_lookup_fixture", "game"}) {
        SCOPED_TRACE(name_space);
        TestContext lookup_context;
        auto const source{std::string{R"((schema lookup :header "Lookup.h" :namespace )"} +
                          name_space + R"(
          (integer-scalar Byte :bit-width 8 (projections (cpp)))
          (packed-record Value (member data @Byte) (projections (cpp)))))"};
        auto const lookup_files{
            render_test_manifest(lookup_context,
                                 parse_test_manifest(lookup_context, source).value())
                .value()};
        ASSERT_EQ(lookup_files.size(), 1U);
        auto const& output{lookup_files.front().content};
        auto const inside_ioj{std::string_view{name_space}.starts_with("ioj")};
        for (auto const symbol : {"PackedField<", "PackedValueBase<", "PackedStorage<"}) {
            SCOPED_TRACE(symbol);
            EXPECT_TRUE(output.contains(symbol));
            EXPECT_EQ(output.contains("ioj::" + std::string{symbol}), !inside_ioj);
        }

        TestContext hidden_context;
        auto const hidden_source{std::string{R"((schema hidden :header "Hidden.h" :namespace )"} +
                                 name_space + R"(
          (packed-record Hidden
            (member packed_insert std::uint8_t) (member packed_extract std::uint8_t)
            (projections (cpp)))))"};
        auto const hidden_files{
            render_test_manifest(hidden_context,
                                 parse_test_manifest(hidden_context, hidden_source).value())
                .value()};
        ASSERT_EQ(hidden_files.size(), 1U);
        expect_contains_all(
            hidden_files.front().content,
            {"insert<decltype(packed_insert_layout)>", "extract<decltype(packed_extract_layout)>"});
    }
}

TEST(PackedRecord, QualifiedLogicalReferencesNeedNoCppSpelling) {
    TestContext ctx;
    auto const graph{schema::resolve_type_graph(ctx.diagnostics,
                                                parse_test_manifest(ctx, R"(
      (schema logical
        (integer-scalar Index :bit-width 24)
        (record Target (member index @Index)))
      (schema owners :header "Owners.h"
        (packed-record Handle
          (member target @logical/Target)
          (projections (cpp))))
    )")
                                                    .value())
                         .value()};
    auto const& layout{graph.bit_layout(*find_test_type(graph, "owners", "Handle"))};
    EXPECT_EQ(layout.encoded_bits, 24U);
    EXPECT_EQ(placement(layout, "target_index").offset, 0U);

    TestContext duplicate_context;
    auto const duplicates{parse_test_manifest(duplicate_context, R"(
      (schema first :header "First.h" :namespace shared
        (integer-scalar Value :bit-width 8 (projections (cpp))))
      (schema second :header "Second.h" :namespace shared
        (integer-scalar Value :bit-width 16 (projections (cpp))))
    )")
                              .value()};
    EXPECT_TRUE(schema::resolve_type_graph(duplicate_context.diagnostics, duplicates));
}

TEST(PackedRecord, ProjectedDescendantsAreDefinedBeforeOwnersAcrossLogicalIntermediates) {
    TestContext ctx;
    auto const files{render_test_manifest(ctx,
                                          parse_test_manifest(ctx, R"(
      (schema values :header "Values.h"
        (packed-record Owner
          (member nested @Logical) (projections (cpp)))
        (record Logical (member child @Child))
        (packed-record Child
          (member value @Byte) (projections (cpp)))
        (integer-scalar Byte :bit-width 8))
    )")
                                              .value())
                         .value()};
    ASSERT_EQ(files.size(), 1U);
    auto const& output{files.front().content};
    EXPECT_LT(output.find("struct Child :"), output.find("struct Owner :"));
    EXPECT_TRUE(output.contains("nested_child()"));
}

TEST(PackedRecord, EmptyRecordsPreserveGapsInMostSignificantFirstOrder) {
    TestContext ctx;
    auto const manifest{parse_test_manifest(ctx, R"(
      (schema values :header "Values.h"
        (integer-scalar Version :bit-width 4)
        (integer-scalar Length :bit-width 16)
        (packed-record Padding12 :bits 12)
        (packed-record Header :bits 32 :bit-order msb-first
          (member version @Version) (member future @Padding12) (member length @Length)
          (projections (cpp))))
    )")
                            .value()};
    auto const graph{schema::resolve_type_graph(ctx.diagnostics, manifest).value()};
    auto const& layout{graph.bit_layout(*find_test_type(graph, "values", "Header"))};
    EXPECT_EQ(placement(layout, "version").offset, 28U);
    EXPECT_EQ(placement(layout, "length").offset, 0U);
    EXPECT_EQ(placement(layout, "future").bits, 12U);

    auto const files{render_test_manifest(ctx, manifest).value()};
    ASSERT_EQ(files.size(), 1U);
    expect_contains_none(files.front().content, {" future()", "set_future(", "future_value"});
}

TEST(TaggedUnion, ResolvesOwnedEnumSparseCasesAndNestedLogicalExtent) {
    TestContext ctx;
    auto const manifest{parse_test_manifest(ctx, R"(
      (schema values :header "Values.h"
        (integer-scalar Index :bit-width 9)
        (tagged-union Choice
          (tag Operation :helpers (to-serialized-string))
          (case First @Index :value 1 :serialized-name "first")
          (case Second @Index :value 5 :serialized-name "second")
          (case Empty :value 7 :serialized-name "empty")
          (projections (cpp)))
        (packed-record Pair (member left @Choice) (member right @Choice)
          (projections (cpp))))
    )")
                            .value()};
    auto const graph{schema::resolve_type_graph(ctx.diagnostics, manifest).value()};
    auto const choice{*find_test_type(graph, "values", "Choice")};
    auto const tag{*find_test_type(graph, "values", "Operation")};
    auto const definition{graph.definition(choice)};
    EXPECT_EQ(definition.kind(), schema::TypeDefinitionKind::tagged_union);
    EXPECT_EQ(graph.definition(tag).kind(), schema::TypeDefinitionKind::enumeration);
    auto const& layout{graph.bit_layout(choice)};
    EXPECT_EQ(layout.encoded_bits, 12U);
    EXPECT_EQ(layout.storage_bits, 16U);
    EXPECT_EQ(placement(layout, "kind").bits, 3U);
    EXPECT_EQ(placement(layout, "first").offset, 3U);
    EXPECT_EQ(placement(layout, "second").offset, 3U);
    ASSERT_EQ(layout.tagged_cases.size(), 3U);
    EXPECT_EQ(layout.tagged_cases[0].guard.value, 1U);
    EXPECT_EQ(layout.tagged_cases[1].guard.value, 5U);
    EXPECT_EQ(layout.tagged_cases[2].guard.value, 7U);
    EXPECT_FALSE(
        schema::is_valid(graph.definitions().children.semantic_type[layout.tagged_cases[2].child]));
    auto const& pair{graph.bit_layout(*find_test_type(graph, "values", "Pair"))};
    EXPECT_EQ(pair.encoded_bits, 24U);
    auto const left_kind_parent{placement(pair, "left_kind").parent};
    ASSERT_TRUE(schema::is_valid(left_kind_parent));
    EXPECT_EQ(&pair.placements[left_kind_parent.value], &placement(pair, "left"));
    EXPECT_FALSE(schema::is_valid(placement(pair, "left").parent));
    EXPECT_EQ(placement(pair, "right_kind").offset, 12U);
}

TEST(TaggedUnion, EmptyCaseNeedsOnlyAnInferredOneBitTag) {
    TestContext ctx;
    auto const graph{schema::resolve_type_graph(ctx.diagnostics,
                                                parse_test_manifest(ctx, R"(
      (schema values (tagged-union Action (case Idle)))
    )")
                                                    .value())
                         .value()};
    auto const& layout{graph.bit_layout(*find_test_type(graph, "values", "Action"))};
    EXPECT_TRUE(find_test_type(graph, "values", "ActionKind"));
    EXPECT_EQ(layout.encoded_bits, 1U);
    EXPECT_EQ(layout.storage_bits, 8U);
    ASSERT_EQ(layout.placements.size(), 1U);
    EXPECT_TRUE(layout.placements.front().flags.discriminator());
    EXPECT_EQ(layout.tagged_cases.size(), 1U);
    EXPECT_FALSE(layout.default_raw_value.has_value());
}

TEST(PackedRecord, DefaultsIncludeSignedValuesAndGaps) {
    TestContext ctx;
    auto const manifest{parse_test_manifest(ctx, R"(
      (schema values :header "Values.h"
        (integer-scalar Low :bit-width 3)
        (integer-scalar Delta :bit-width 5 :signed true)
        (packed-record Padding2 :bits 2)
        (packed-record Defaults :bits 16
          (member low @Low :default 5) (member gap @Padding2)
          (member delta @Delta :default -3) (projections (cpp)))
        (packed-record SameInvalid :invalid-value 253
          (member data std::uint8_t) (projections (cpp)))
        (packed-record DistinctInvalid :invalid-value 254
          (member data std::uint8_t :default 7) (projections (cpp)))
)
    )")
                            .value()};
    auto const graph{schema::resolve_type_graph(ctx.diagnostics, manifest).value()};
    auto const& layout{graph.bit_layout(*find_test_type(graph, "values", "Defaults"))};
    EXPECT_EQ(layout.default_raw_value, std::uint64_t{5U | (29U << 5)});
    EXPECT_EQ(graph.bit_layout(*find_test_type(graph, "values", "SameInvalid")).default_raw_value,
              253U);
    EXPECT_EQ(
        graph.bit_layout(*find_test_type(graph, "values", "DistinctInvalid")).default_raw_value,
        7U);
}

class InvalidPackedRecord : public testing::TestWithParam<char const*> {};

TEST_P(InvalidPackedRecord, RejectsInvalidSchemaBeforeEmission) {
    TestContext ctx;
    auto const parsed{parse_test_manifest(ctx, GetParam())};
    EXPECT_FALSE(parsed && render_test_manifest(ctx, *parsed));
}

INSTANTIATE_TEST_SUITE_P(
    UnifiedValidation,
    InvalidPackedRecord,
    testing::Values(
        R"((schema m :header "M.h" (integer-scalar Byte :bit-width 8)
      (packed-record R (member value @Byte :kind unsigned) (projections (cpp)))))",
        R"((schema m :header "M.h" (packed-value R :storage std::uint32_t
      (field value std::uint32_t :bits 32))))",
        R"((schema m :header "M.h" (tagged-union R :discriminant std::uint8_t
      (alternative value std::uint32_t :tag Value))))",
        R"((schema m (tagged-union R (case A :value 1) (case B :value 1))))",
        R"((schema m (tagged-union R (case A :value -1))))",
        R"((schema m (tagged-union R (case A :value "unknown"))))",
        R"((schema m (tagged-union R (case A std::uint64_t))))",
        R"((schema m (tagged-union R (case A @R))))",
        R"((schema m (tagged-union R (case A)) (record RKind)))",
        R"((schema m (tagged-union R :bits 2 (case A std::uint8_t))))",
        R"((schema m :header "M.h" (tagged-union R (case Switch std::uint8_t) (projections (cpp)))))",
        R"((schema m :header "M.h" (integer-scalar Byte :bit-width 8)
      (packed-record R :bits 7 (member value @Byte) (projections (cpp)))))",
        R"((schema m :header "M.h" (integer-scalar Wide :bit-width 64)
      (packed-record R (member first @Wide) (member second @Wide) (projections (cpp)))))",
        R"((schema m :header "M.h" (packed-record R (member value std::string) (projections (cpp)))))",
        R"((schema m :header "M.h" (packed-record R (member value @Missing) (projections (cpp)))))",
        R"((schema m :header "M.h" (integer-scalar Byte :bit-width 8)
      (packed-record R (member raw_value @Byte) (projections (cpp)))))",
        R"((schema m :header "M.h" (integer-scalar Byte :bit-width 8)
      (packed-record R (member from_canonical_raw @Byte) (projections (cpp)))))",
        R"((schema m :header "M.h"
      (packed-record FooBar (member data std::uint8_t :default 1) (projections (cpp)))
      (packed-record Foo_Bar (member data std::uint8_t :default 2) (projections (cpp)))))",
        R"((schema m :header "M.h"
      (integer-scalar detail :bit-width 8 (projections (cpp)))))",
        R"((schema m :header "M.h"
      (record detail (member data std::uint8_t) (projections (cpp)))
      (integer-scalar Byte :bit-width 8 (projections (cpp)))))",
        R"((schema m :header "M.h"
      (integer-scalar Byte :bit-width 8 (projections (cpp)))
      (record detail (member data std::uint8_t) (projections (cpp)))))",
        R"((schema a :header "A.h" :namespace shared
      (packed-record FooBar (member data std::uint8_t :default 1) (projections (cpp))))
      (schema b :header "B.h" :namespace shared
      (packed-record Foo_Bar (member data std::uint8_t :default 2) (projections (cpp)))))",
        R"((schema a :header "A.h" :namespace shared::detail
      (record ByteBase (member data std::uint8_t) (projections (cpp))))
      (schema b :header "B.h" :namespace shared
      (integer-scalar Byte :bit-width 8 (projections (cpp)))))",
        R"((schema m :header "M.h" (integer-scalar Byte :bit-width 8) (record Nested (member b @Byte))
      (packed-record R (member a @Nested) (member a_b @Byte) (projections (cpp)))))",
        R"((schema m :header "M.h" (integer-scalar Byte :bit-width 8)
      (packed-record R (member value @Byte :default 256) (projections (cpp)))))",
        R"((schema m :header "M.h" (integer-scalar Health :bit-width 8 :minimum 0 :maximum 100)
      (packed-record R (member value @Health :default 101) (projections (cpp)))))",
        R"((schema m :header "M.h" (packed-record R (member self @R) (projections (cpp)))))"));

} // namespace
} // namespace lispb::cpp
