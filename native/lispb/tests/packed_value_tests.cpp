#include "compiler_test_context.h"
#include "test_utilities.h"
#include "text_expectations.h"

#include <lispb/schema/bit_layout.h>
#include <lispb/schema/source_renderer.h>
#include <lispb/schema/type_graph.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <string_view>

namespace lispb::codegen {
using lispb::test_support::expect_contains_all;
using lispb::test_support::expect_contains_none;
namespace {

auto placement(schema::BitLayout const& layout, std::string_view path)
    -> schema::BitPlacement const& {
    auto const found{std::ranges::find(layout.placements, path, &schema::BitPlacement::path)};
    EXPECT_NE(found, layout.placements.end());
    if (found == layout.placements.end()) {
        throw std::runtime_error{"Missing bit placement"};
    }
    return *found;
}

TEST(PackedRecord, NestedLayoutIsIndependentOfCppStorage) {
    CompilerTestContext ctx;
    auto const graph{schema::resolve_type_graph(parse_test_manifest(ctx, R"(
      (module values :header "Values.h"
        (integer-scalar Index :bit-width 24)
        (integer-scalar Kind :bit-width 8)
        (record EntityId :layout packed
          (member index @Index) (member kind @Kind)
          (projections (cpp :storage std::uint64_t)))
        (record Owner :layout packed :bits 64
          (member prefix @Kind) (member target @EntityId)
          (projections (cpp))))
    )"))};
    auto const& child{graph.bit_layout(*find_test_type(graph, "values", "EntityId"))};
    auto const& layout{graph.bit_layout(*find_test_type(graph, "values", "Owner"))};
    EXPECT_EQ(child.encoded_bits, 32U);
    EXPECT_EQ(child.storage_bits, 64U);
    EXPECT_EQ(layout.encoded_bits, 64U);
    EXPECT_EQ(placement(layout, "target").offset, 8U);
    EXPECT_EQ(placement(layout, "target").bits, 32U);
    EXPECT_EQ(placement(layout, "target_index").offset, 8U);
    EXPECT_EQ(placement(layout, "target_kind").offset, 32U);
}

TEST(PackedRecord, LogicalRecordsAndArraysHaveFlatConstantOffsets) {
    CompilerTestContext ctx;
    auto manifest{parse_test_manifest(ctx, R"(
      (module values :header "Values.h"
        (integer-scalar Byte :bit-width 8)
        (record Sample (member value @Byte))
        (record Samples :layout packed
          (member samples @Sample :count 3) (projections (cpp))))
    )")};
    auto const graph{schema::resolve_type_graph(manifest)};
    auto const& layout{graph.bit_layout(*find_test_type(graph, "values", "Samples"))};
    EXPECT_EQ(layout.encoded_bits, 24U);
    EXPECT_EQ(placement(layout, "samples_0_value").offset, 0U);
    EXPECT_EQ(placement(layout, "samples_1_value").offset, 8U);
    EXPECT_EQ(placement(layout, "samples_2_value").offset, 16U);
    auto const files{render_test_manifest(ctx, manifest)};
    ASSERT_EQ(files.size(), 1U);
    EXPECT_FALSE(files.front().content.contains("struct Sample\n"));
    EXPECT_TRUE(files.front().content.contains("samples_2_value()"));

    for (auto const name_space : {"ioj", "ioj::packed_lookup_fixture", "game"}) {
        SCOPED_TRACE(name_space);
        CompilerTestContext lookup_context;
        auto const source{std::string{R"((module lookup :header "Lookup.h" :namespace )"} +
                          name_space + R"(
          (integer-scalar Byte :bit-width 8 (projections (cpp)))
          (record Value :layout packed (member data @Byte) (projections (cpp)))))"};
        auto const lookup_files{
            render_test_manifest(lookup_context, parse_test_manifest(lookup_context, source))};
        ASSERT_EQ(lookup_files.size(), 1U);
        auto const& output{lookup_files.front().content};
        auto const inside_ioj{std::string_view{name_space}.starts_with("ioj")};
        for (auto const symbol : {"PackedField<", "PackedValueBase<", "PackedStorage<"}) {
            SCOPED_TRACE(symbol);
            EXPECT_TRUE(output.contains(symbol));
            EXPECT_EQ(output.contains("ioj::" + std::string{symbol}), !inside_ioj);
        }

        CompilerTestContext hidden_context;
        auto const hidden_source{std::string{R"((module hidden :header "Hidden.h" :namespace )"} +
                                 name_space + R"(
          (record Hidden :layout packed
            (member packed_insert std::uint8_t) (member packed_extract std::uint8_t)
            (projections (cpp)))))"};
        auto const hidden_files{render_test_manifest(
            hidden_context, parse_test_manifest(hidden_context, hidden_source))};
        ASSERT_EQ(hidden_files.size(), 1U);
        expect_contains_all(
            hidden_files.front().content,
            {"insert<decltype(packed_insert_layout)>", "extract<decltype(packed_extract_layout)>"});
    }
}

TEST(PackedRecord, QualifiedLogicalReferencesNeedNoCppSpelling) {
    CompilerTestContext ctx;
    auto const graph{schema::resolve_type_graph(parse_test_manifest(ctx, R"(
      (module logical
        (integer-scalar Index :bit-width 24)
        (record Target (member index @Index)))
      (module owners :header "Owners.h"
        (record Handle :layout packed
          (member target @logical/Target)
          (projections (cpp))))
    )"))};
    auto const& layout{graph.bit_layout(*find_test_type(graph, "owners", "Handle"))};
    EXPECT_EQ(layout.encoded_bits, 24U);
    EXPECT_EQ(placement(layout, "target_index").offset, 0U);

    CompilerTestContext duplicate_context;
    auto const duplicates{parse_test_manifest(duplicate_context, R"(
      (module first :header "First.h" :namespace shared
        (integer-scalar Value :bit-width 8 (projections (cpp))))
      (module second :header "Second.h" :namespace shared
        (integer-scalar Value :bit-width 16 (projections (cpp))))
    )")};
    EXPECT_NO_THROW(schema::resolve_type_graph(duplicates));
}

TEST(PackedRecord, ProjectedDescendantsAreDefinedBeforeOwnersAcrossLogicalIntermediates) {
    CompilerTestContext ctx;
    auto const files{render_test_manifest(ctx, parse_test_manifest(ctx, R"(
      (module values :header "Values.h"
        (record Owner :layout packed
          (member nested @Logical) (projections (cpp)))
        (record Logical (member child @Child))
        (record Child :layout packed
          (member value @Byte) (projections (cpp)))
        (integer-scalar Byte :bit-width 8))
    )"))};
    ASSERT_EQ(files.size(), 1U);
    auto const& output{files.front().content};
    EXPECT_LT(output.find("struct Child :"), output.find("struct Owner :"));
    EXPECT_TRUE(output.contains("nested_child()"));
}

TEST(PackedRecord, ReservedAndMostSignificantFirstUseLogicalExtent) {
    CompilerTestContext ctx;
    auto const graph{schema::resolve_type_graph(parse_test_manifest(ctx, R"(
      (module values :header "Values.h"
        (integer-scalar Version :bit-width 4)
        (integer-scalar Length :bit-width 16)
        (record Header :layout packed :bits 32 :bit-order msb-first :byte-order big
          (member version @Version) (reserved future :bits 12) (member length @Length)
          (projections (cpp :storage std::uint64_t))))
    )"))};
    auto const& layout{graph.bit_layout(*find_test_type(graph, "values", "Header"))};
    EXPECT_EQ(placement(layout, "version").offset, 28U);
    EXPECT_EQ(placement(layout, "length").offset, 0U);
    EXPECT_TRUE(placement(layout, "future").flags.reserved());
}

TEST(PackedRecord, UnionAlternativesOverlapAndExplicitExtentPads) {
    CompilerTestContext ctx;
    auto const graph{schema::resolve_type_graph(parse_test_manifest(ctx, R"(
      (module values :header "Values.h"
        (integer-scalar Small :bit-width 8)
        (integer-scalar Large :bit-width 24)
        (union Target @Small @Large)
        (record Value :layout packed :bits 64
          (member prefix @Small) (member target @Target :bits 40) (member tail @Small)
          (projections (cpp))))
    )"))};
    auto const& layout{graph.bit_layout(*find_test_type(graph, "values", "Value"))};
    EXPECT_EQ(placement(layout, "target_small").offset, 8U);
    EXPECT_EQ(placement(layout, "target_large").offset, 8U);
    EXPECT_EQ(placement(layout, "target").bits, 24U);
    EXPECT_EQ(placement(layout, "target").extent, 40U);
    EXPECT_EQ(placement(layout, "tail").offset, 48U);
}

TEST(PackedRecord, TaggedAlternativesResolveGuardsAndDirectNestedAccessors) {
    CompilerTestContext ctx;
    auto manifest{parse_test_manifest(ctx, R"(
      (module values :header "Values.h"
        (integer-scalar Index :bit-width 24)
        (enum Opcode :bit-width 6 (value KillEntity) (value MoveTo) (projections (cpp)))
        (record EntityId :layout packed (member index @Index) (projections (cpp)))
        (record KillEntity (member target @EntityId))
        (record Movement (member destination @Index))
        (union Payload (case KillEntity @KillEntity) (case MoveTo @Movement))
        (record Instruction :layout packed :bits 64
          (member opcode @Opcode) (member payload @Payload :bits 58 :tag opcode)
          (projections (cpp))))
    )")};
    auto const graph{schema::resolve_type_graph(manifest)};
    auto const& layout{graph.bit_layout(*find_test_type(graph, "values", "Instruction"))};
    EXPECT_TRUE(placement(layout, "opcode").flags.discriminator());
    auto const& target{placement(layout, "payload_kill_entity_target_index")};
    ASSERT_EQ(target.guards.size(), 1U);
    EXPECT_EQ(target.offset, 6U);
    EXPECT_EQ(target.guards.front().offset, 0U);
    EXPECT_EQ(target.guards.front().bits, 6U);
    EXPECT_EQ(target.guards.front().value, 0U);
    EXPECT_EQ(placement(layout, "payload_move_to_destination").guards.front().value, 1U);
    auto const files{render_test_manifest(ctx, manifest)};
    ASSERT_EQ(files.size(), 1U);
    auto const& output{files.front().content};
    expect_contains_all(output,
                        {"payload_kill_entity_target_index()",
                         "set_payload_kill_entity_target_index(",
                         "make_payload_kill_entity(",
                         "payload_kill_entity_target()",
                         "switch (opcode())",
                         "case Opcode::KillEntity:",
                         "case Opcode::MoveTo:",
                         "assert((opcode() == Opcode::KillEntity));"});
    expect_contains_none(output,
                         {"set_opcode(",
                          "payload_kill_entity_target().index()",
                          "is_valid_opcode(extract<decltype(opcode_layout)>())"});
}

TEST(TaggedUnion, ResolvesOwnedEnumSparseCasesAndNestedLogicalExtent) {
    CompilerTestContext ctx;
    auto const manifest{parse_test_manifest(ctx, R"(
      (module values :header "Values.h"
        (integer-scalar Index :bit-width 9)
        (tagged-union Choice :layout packed
          (tag Operation :native-api true :helpers (to-serialized-string))
          (case First @Index :value 1 :serialized-name "first")
          (case Second @Index :value 5 :serialized-name "second")
          (case Empty :value 7 :serialized-name "empty")
          (projections (cpp :storage std::uint32_t)))
        (record Pair :layout packed (member left @Choice) (member right @Choice)
          (projections (cpp))))
    )")};
    auto const graph{schema::resolve_type_graph(manifest)};
    auto const choice{*find_test_type(graph, "values", "Choice")};
    auto const tag{*find_test_type(graph, "values", "Operation")};
    auto const definition{graph.definition(choice)};
    EXPECT_EQ(definition.kind(), schema::TypeDefinitionKind::tagged_union);
    EXPECT_EQ(graph.definition(tag).kind(), schema::TypeDefinitionKind::enumeration);
    auto const& layout{graph.bit_layout(choice)};
    EXPECT_EQ(layout.encoded_bits, 12U);
    EXPECT_EQ(layout.storage_bits, 32U);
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

    auto const source{
        schema::render_module_source(manifest.declarations, manifest.modules.front())};
    expect_contains_all(
        source, {"(tagged-union Choice", "(tag Operation", "(case Empty", "serialized-name"});
    EXPECT_EQ(source.find("(enum Operation"), std::string::npos);
    CompilerTestContext roundtrip;
    auto const reparsed{parse_test_manifest(roundtrip, source)};
    EXPECT_EQ(schema::render_module_source(reparsed.declarations, reparsed.modules.front()),
              source);
}

TEST(TaggedUnion, EmptyCaseNeedsOnlyAnInferredOneBitTag) {
    CompilerTestContext ctx;
    auto const graph{schema::resolve_type_graph(parse_test_manifest(ctx, R"(
      (module values (tagged-union Action (case Idle)))
    )"))};
    auto const& layout{graph.bit_layout(*find_test_type(graph, "values", "Action"))};
    EXPECT_TRUE(find_test_type(graph, "values", "ActionKind"));
    EXPECT_EQ(layout.encoded_bits, 1U);
    EXPECT_EQ(layout.storage_bits, 8U);
    ASSERT_EQ(layout.placements.size(), 1U);
    EXPECT_TRUE(layout.placements.front().flags.discriminator());
    EXPECT_EQ(layout.tagged_cases.size(), 1U);
    EXPECT_FALSE(layout.default_raw_value.has_value());
}

TEST(PackedRecord, FixedEncodingsComposeWithoutStandaloneProjection) {
    CompilerTestContext ctx;
    auto const manifest{parse_test_manifest(ctx, R"(
      (module values :header "Values.h"
        (integer-scalar Health :bit-width 8 :minimum 0 :maximum 100)
        (fixed-point Velocity :total-bits 12 :form (binary-point :signed true :fractional-bits 4))
        (fixed-point Factor :total-bits 8 :form (range :minimum 0.0625 :maximum 16))
        (linear-quantized Quantized :source @Health :bits 6 :reserved-codes 1 :clipping clamp)
        (mini-float Position :sign-bits 1 :exponent-bits 5 :significand-bits 6 :bias 15)
        (record State :layout packed
          (member velocity @Velocity) (member health @Quantized) (member position @Position)
          (member factor @Factor)
          (projections (cpp))))
    )")};
    auto const graph{schema::resolve_type_graph(manifest)};
    auto const& layout{graph.bit_layout(*find_test_type(graph, "values", "State"))};
    EXPECT_EQ(layout.encoded_bits, 38U);
    EXPECT_EQ(placement(layout, "velocity").bits, 12U);
    EXPECT_EQ(placement(layout, "health").offset, 12U);
    EXPECT_EQ(placement(layout, "position").offset, 18U);
    auto const files{render_test_manifest(ctx, manifest)};
    ASSERT_EQ(files.size(), 1U);
    EXPECT_NE(files.front().content.find("Range: [-2048 / 16, 2047 / 16]; step: 0.0625."),
              std::string::npos);
    EXPECT_NE(files.front().content.find("Range: [0.0625, 16]; step: 0.0625."), std::string::npos);
}

TEST(PackedRecord, DefaultsIncludeSignedValuesAndReservedBits) {
    CompilerTestContext ctx;
    auto const manifest{parse_test_manifest(ctx, R"(
      (module values :header "Values.h"
        (integer-scalar Low :bit-width 3)
        (integer-scalar Delta :bit-width 5 :signed true)
        (record Defaults :layout packed :bits 16
          (member low @Low :default 5) (reserved gap :bits 2)
          (member delta @Delta :default -3) (projections (cpp)))
        (record SameInvalid :layout packed :invalid-value 253
          (member data std::uint8_t) (projections (cpp)))
        (record DistinctInvalid :layout packed :invalid-value 254
          (member data std::uint8_t :default 7) (projections (cpp)))
        (enum Kind :bit-width 1 (value First) (value Second) (projections (cpp)))
        (union Payload (case First @Low) (case Second @Delta))
        (record TaggedInvalid :layout packed :bits 8 :invalid-value 255
          (member kind @Kind) (member data @Payload :tag kind) (projections (cpp))))
    )")};
    auto const graph{schema::resolve_type_graph(manifest)};
    auto const& layout{graph.bit_layout(*find_test_type(graph, "values", "Defaults"))};
    EXPECT_EQ(layout.default_raw_value, std::uint64_t{5U | (29U << 5)});
    EXPECT_EQ(graph.bit_layout(*find_test_type(graph, "values", "SameInvalid")).default_raw_value,
              253U);
    EXPECT_EQ(
        graph.bit_layout(*find_test_type(graph, "values", "DistinctInvalid")).default_raw_value,
        7U);
    EXPECT_EQ(graph.bit_layout(*find_test_type(graph, "values", "TaggedInvalid")).default_raw_value,
              255U);
}

class InvalidPackedRecord : public testing::TestWithParam<char const*> {};

TEST_P(InvalidPackedRecord, RejectsInvalidSchemaBeforeEmission) {
    CompilerTestContext ctx;
    EXPECT_THROW(render_test_manifest(ctx, parse_test_manifest(ctx, GetParam())), std::exception);
}

INSTANTIATE_TEST_SUITE_P(
    UnifiedValidation,
    InvalidPackedRecord,
    testing::Values(
        R"((module m :header "M.h" (fixed-point F :signed false :total-bits 8 :fractional-bits 4)))",
        R"((module m :header "M.h" (fixed-point F :total-bits 8 :form (range :minimum 0))))",
        R"((module m :header "M.h" (fixed-point F :total-bits 8 :form (binary-point :signed false :fractional-bits 4 :minimum 0))))",
        R"((module m :header "M.h" (fixed-point F :total-bits 8 :form (range :minimum 0 :maximum 1 :signed true))))",
        R"((module m :header "M.h" (integer-scalar Byte :bit-width 8)
      (record R :layout packed (member value @Byte :kind unsigned) (projections (cpp)))))",
        R"((module m :header "M.h" (packed-value R :storage std::uint32_t
      (field value std::uint32_t :bits 32))))",
        R"((module m :header "M.h" (tagged-union R :discriminant std::uint8_t
      (alternative value std::uint32_t :tag Value))))",
        R"((module m (tagged-union R (case A :value 1) (case B :value 1))))",
        R"((module m (tagged-union R (case A :value -1))))",
        R"((module m (tagged-union R (case A :value "unknown"))))",
        R"((module m (tagged-union R (case A std::uint64_t))))",
        R"((module m (tagged-union R (case A @R))))",
        R"((module m (tagged-union R (case A)) (record RKind)))",
        R"((module m (tagged-union R :bits 2 (case A std::uint8_t))))",
        R"((module m :header "M.h" (tagged-union R (case Switch std::uint8_t) (projections (cpp)))))",
        R"((module m :header "M.h" (integer-scalar Byte :bit-width 8)
      (record R :layout packed :bits 7 (member value @Byte) (projections (cpp)))))",
        R"((module m :header "M.h" (integer-scalar Byte :bit-width 8)
      (record R :layout packed (member value @Byte :bits 7) (projections (cpp)))))",
        R"((module m :header "M.h" (integer-scalar Wide :bit-width 64)
      (record R :layout packed (member first @Wide) (member second @Wide) (projections (cpp)))))",
        R"((module m :header "M.h" (integer-scalar Byte :bit-width 8)
      (record R :layout packed (member value @Byte) (projections (cpp :storage std::int32_t)))))",
        R"((module m :header "M.h" (integer-scalar Wide :bit-width 24)
      (record R :layout packed (member value @Wide) (projections (cpp :storage std::uint16_t)))))",
        R"((module m :header "M.h" (record R :layout packed (member value std::string) (projections (cpp)))))",
        R"((module m :header "M.h" (record R :layout packed (member value @Missing) (projections (cpp)))))",
        R"((module m :header "M.h" (integer-scalar Byte :bit-width 8)
      (record R :layout packed (member raw_value @Byte) (projections (cpp)))))",
        R"((module m :header "M.h" (integer-scalar Byte :bit-width 8)
      (record R :layout packed (member from_canonical_raw @Byte) (projections (cpp)))))",
        R"((module m :header "M.h"
      (record FooBar :layout packed (member data std::uint8_t :default 1) (projections (cpp)))
      (record Foo_Bar :layout packed (member data std::uint8_t :default 2) (projections (cpp)))))",
        R"((module m :header "M.h"
      (integer-scalar detail :bit-width 8 (projections (cpp)))))",
        R"((module m :header "M.h"
      (record detail (member data std::uint8_t) (projections (cpp)))
      (integer-scalar Byte :bit-width 8 (projections (cpp)))))",
        R"((module m :header "M.h"
      (integer-scalar Byte :bit-width 8 (projections (cpp)))
      (record detail (member data std::uint8_t) (projections (cpp)))))",
        R"((module a :header "A.h" :namespace shared
      (record FooBar :layout packed (member data std::uint8_t :default 1) (projections (cpp))))
      (module b :header "B.h" :namespace shared
      (record Foo_Bar :layout packed (member data std::uint8_t :default 2) (projections (cpp)))))",
        R"((module a :header "A.h" :namespace shared::detail
      (record ByteBase (member data std::uint8_t) (projections (cpp))))
      (module b :header "B.h" :namespace shared
      (integer-scalar Byte :bit-width 8 (projections (cpp)))))",
        R"((module m :header "M.h" (integer-scalar Byte :bit-width 8) (record Nested (member b @Byte))
      (record R :layout packed (member a @Nested) (member a_b @Byte) (projections (cpp)))))",
        R"((module m :header "M.h" (integer-scalar Byte :bit-width 8)
      (record R :layout packed (member value @Byte :default 256) (projections (cpp)))))",
        R"((module m :header "M.h" (integer-scalar Health :bit-width 8 :minimum 0 :maximum 100)
      (record R :layout packed (member value @Health :default 101) (projections (cpp)))))",
        R"((module m :header "M.h" (integer-scalar Byte :bit-width 8) (union Payload @Byte)
      (record R :layout packed (member payload @Payload :tag missing) (projections (cpp)))))",
        R"((module m :header "M.h" (integer-scalar Byte :bit-width 8) (union Payload @Byte)
      (record R :layout packed (member tag @Byte) (member payload @Payload :tag tag) (projections (cpp)))))",
        R"((module m :header "M.h" (integer-scalar Byte :bit-width 8)
      (enum Tag :bit-width 2 (value First) (projections (cpp))) (union Payload (case Missing @Byte))
      (record R :layout packed (member tag @Tag) (member payload @Payload :tag tag) (projections (cpp)))))",
        R"((module m :header "M.h" (integer-scalar Byte :bit-width 8)
      (enum Tag :bit-width 2 (value First :value 0) (value Alias :value 0) (projections (cpp)))
      (union Payload (case First @Byte) (case Alias @Byte))
      (record R :layout packed (member tag @Tag) (member payload @Payload :tag tag) (projections (cpp)))))",
        R"((module m :header "M.h" (record R :layout packed (member self @R) (projections (cpp)))))"));

} // namespace
} // namespace lispb::codegen
