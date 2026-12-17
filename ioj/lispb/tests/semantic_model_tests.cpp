#include "test_context.h"
#include "test_utilities.h"

#include <lispb/cpp/indices.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/schema/declarations/child_occurrences.h>
#include <lispb/schema/declarations/declaration_handle.h>
#include <lispb/schema/declarations/declarations.h>
#include <lispb/schema/declarations/enum_schemas.h>
#include <lispb/schema/declarations/enumerator_schemas.h>
#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/declarations/integer_scalar_schemas.h>
#include <lispb/schema/declarations/manifest.h>
#include <lispb/schema/declarations/output_groups.h>
#include <lispb/schema/declarations/packed_integer_value.h>
#include <lispb/schema/declarations/packed_named_code_schemas.h>
#include <lispb/schema/declarations/record_schemas.h>
#include <lispb/schema/declarations/type_refs.h>
#include <lispb/schema/enum_domains.h>
#include <lispb/schema/enum_signedness.h>
#include <lispb/schema/indices.h>
#include <lispb/schema/record_types.h>
#include <lispb/schema/resolved_children.h>
#include <lispb/schema/soa_columns.h>
#include <lispb/schema/soa_types.h>
#include <lispb/schema/type_graph.h>

#include <gtest/gtest.h>

#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace lispb {
namespace {

TEST(SemanticTypeGraph, ResolvesForwardReferencesAcrossKindsWithMatchingRowIndices) {
    TestContext ctx;
    auto const manifest{cpp::parse_ok(ctx, R"(
(packed-record Frame
  (member phase @Phase)
  (member count @Count)
  (member ready bool))
(integer-scalar Count :bit-width 5)
(enum Phase :bit-width 2 (value Idle) (value Done))
(export-cpp (header "Frame.h" Frame Phase Count))
)")};
    auto const graph{cpp::resolve_ok(ctx, manifest)};
    auto const frame{*cpp::find_test_type(ctx.strings, graph, "Frame")};
    auto const phase{*cpp::find_test_type(ctx.strings, graph, "Phase")};
    auto const count{*cpp::find_test_type(ctx.strings, graph, "Count")};
    auto const& layout{graph.bit_layout(frame)};
    ASSERT_EQ(layout.placements.size(), 3U);
    EXPECT_EQ(layout.encoded_bits, 8U);
    EXPECT_EQ(layout.placements[0].type, phase);
    EXPECT_EQ(layout.placements[0].bits, 2U);
    EXPECT_EQ(layout.placements[1].type, count);
    EXPECT_EQ(layout.placements[1].bits, 5U);
    EXPECT_EQ(layout.placements[2].type, TypeId::boolean());
    EXPECT_EQ(layout.placements[2].bits, 1U);

    auto const order{cpp::export_ok(ctx, manifest, graph).order.at(manifest.modules.front())};
    ASSERT_EQ(order.size(), 3U);
    EXPECT_EQ(order[0], phase.declaration());
    EXPECT_EQ(order[1], count.declaration());
    EXPECT_EQ(order[2], frame.declaration());
}

TEST(SemanticTypeGraph, PreservesExplicitEnumSemanticWidth) {
    TestContext ctx;
    auto const manifest{lispb::cpp::parse_ok(ctx, R"(
(enum State :bit-width 3 :signed false
            (value Idle :value 0)
            (value Active :value 7 :sentinel true))

(export-cpp (header "States.h" State))
)")};
    auto const graph{cpp::resolve_ok(ctx, manifest)};
    auto const state{cpp::find_test_type(ctx.strings, graph, "State")};
    ASSERT_TRUE(state.has_value());
    auto const& domains{graph.enum_domains()};
    auto const enumeration{state->declaration()};
    auto const domain{domains.find(enumeration)};
    auto const& declarations{ctx.declarations};
    auto const values{declarations.items(declarations.enums.values[enumeration])};
    EXPECT_EQ(domains.width[domain], 3);
    EXPECT_EQ(domains.signedness[domain], EnumSignedness::unsigned_);
    ASSERT_EQ(values.size(), 2U);
    EXPECT_FALSE(declarations.enumerators.sentinel[values[0]]);
    EXPECT_TRUE(declarations.enumerators.sentinel[values[1]]);
    EXPECT_NE(domains.count_value[domain], values[1]);
}

TEST(SemanticTypeGraph, FindsContiguousEnumValidationRangesWithoutChangingCodes) {
    auto const check = [](std::string_view body,
                          std::optional<ioj::MinMax<std::uint64_t>> expected) {
        SCOPED_TRACE(body);
        TestContext ctx;
        auto const source{std::string{"(enum State "} + std::string{body} + ")"};
        auto const manifest{lispb::cpp::parse_ok(ctx, source)};
        auto const graph{cpp::resolve_ok(ctx, manifest)};
        auto const enumeration{cpp::find_test_type(ctx.strings, graph, "State")->declaration()};
        auto const& domains{graph.enum_domains()};
        EXPECT_EQ(domains.contiguous_value_range(domains.find(enumeration)), expected);
    };
    check("(value First) (value Second) (value Third)", ioj::MinMax<std::uint64_t>{0, 2});
    check("(value Last :value 9) (value First :value 7) (value Middle :value 8) "
          "(value Alias :value 8)",
          ioj::MinMax<std::uint64_t>{7, 9});
    check(":count COUNT (value First) (value Second) (value COUNT)",
          ioj::MinMax<std::uint64_t>{0, 1});
    check("(value First :value 4) (value Reserved :value 5 :sentinel true) (value Last :value 6)",
          ioj::MinMax<std::uint64_t>{4, 6});
    check("(value First :value 18446744073709551614) (value Last)",
          ioj::MinMax<std::uint64_t>{18446744073709551614ULL, 18446744073709551615ULL});
    check("(value Last :value 18446744073709551615)",
          ioj::MinMax<std::uint64_t>{18446744073709551615ULL, 18446744073709551615ULL});
    check(":count COUNT (value First) (value COUNT :value 17)", ioj::MinMax<std::uint64_t>{0, 0});
    check("(value First :value 0) (value Last :value 2)", std::nullopt);
    check("(value First :value -1) (value Last)", std::nullopt);
    TestContext invalid;
    EXPECT_FALSE(
        lispb::cpp::parse_test_manifest(invalid, R"((enum State (value First :value EXTERNAL)))"));
}

TEST(SemanticTypeGraph, KeepsDerivedEnumBackingOutOfResolvedOccurrences) {
    TestContext ctx;
    auto const manifest{lispb::cpp::parse_ok(ctx, R"(
(enum State :bit-width 3 :signed false
            (value Idle :value 0)
            (value Active :value 7))

(export-cpp (header "States.h" State))
)")};
    auto const graph{cpp::resolve_ok(ctx, manifest)};
    auto const state{lispb::cpp::find_test_type(ctx.strings, graph, "State")};
    ASSERT_TRUE(state.has_value());
    EXPECT_TRUE(ctx.declarations.type_refs.name.empty());
}

TEST(SemanticTypeGraph, ResolvesStandaloneIntegerScalarWithoutPhysicalFacts) {
    TestContext ctx;
    auto const& declarations{ctx.declarations};
    auto const manifest{lispb::cpp::parse_ok(ctx, R"(
(integer-scalar DamageReason :signed false :minimum 0 :maximum 10
            (code Unknown :value 0)
            (code Invalid :value 15 :sentinel true)
            (relation offset_into @EntityTable :unit bytes))
          (integer-scalar EntityTable :signed false :minimum 0 :maximum 1023 :bit-width 10)
)")};
    auto const graph{cpp::resolve_ok(ctx, manifest)};
    auto const scalar_id{lispb::cpp::find_test_type(ctx.strings, graph, "DamageReason")};
    ASSERT_TRUE(scalar_id.has_value());
    auto const& node{*scalar_id};
    ASSERT_EQ(node.kind(), LanguageKeyword::integer_scalar);
    auto const relationship{graph.definitions().scalar_relationships[node]};

    auto const& domains{declarations.integer_domains};
    auto const domain{declarations.integer_scalars.domain[node.declaration()]};
    EXPECT_FALSE(domains.signedness[domain]);
    EXPECT_EQ(domains.minimum_value[domain], lispb::PackedIntegerValue{0});
    EXPECT_EQ(domains.maximum_value[domain], lispb::PackedIntegerValue{10});
    EXPECT_EQ(domains.bit_width[domain].get(), 4U);
    ASSERT_EQ(domains.named_codes[domain].size(), 2U);
    EXPECT_TRUE(declarations.packed_named_codes
                    .sentinel[declarations.items(domains.named_codes[domain])[1]]);
    ASSERT_TRUE(is_valid(relationship));
    auto const target{lispb::cpp::find_test_type(ctx.strings, graph, "EntityTable")};
    ASSERT_TRUE(target.has_value());
    EXPECT_EQ(graph.type(relationship), *target);
}

TEST(SemanticTypeGraph, RejectsIntegerScalarRelationshipToExternalLeaf) {
    TestContext ctx;
    auto const manifest{lispb::cpp::parse_ok(ctx,
                                             R"(
(external-type external_table) (export-cpp (map external_table "project::ExternalTable"))
        (integer-scalar EntityIndex :signed false :minimum 0 :maximum 1023 :bit-width 10
 (relation index_into @external_table))
)")};
    EXPECT_FALSE(resolve_type_graph(ctx.diagnostics, manifest));
}

TEST(SemanticTypeGraph, ResolvesPackedIntegerScalarDomainAndLayout) {
    TestContext ctx;
    auto const manifest{lispb::cpp::parse_ok(ctx, R"(
(integer-scalar Health :minimum 0 :maximum 1000
          (code Invalid :value 4095 :sentinel true))
      (packed-record Status (member health @Health))

(export-cpp (header "Packed.h" (namespace project Status)))
)")};
    auto const graph{cpp::resolve_ok(ctx, manifest)};
    auto const health{*lispb::cpp::find_test_type(ctx.strings, graph, "Health")};
    auto const status{*lispb::cpp::find_test_type(ctx.strings, graph, "Status")};
    auto const& domains{ctx.declarations.integer_domains};
    auto const domain{ctx.declarations.integer_scalars.domain[health.declaration()]};
    EXPECT_EQ(domains.bit_width[domain].get(), 12U);
    EXPECT_EQ(domains.minimum_value[domain], lispb::PackedIntegerValue{0});
    EXPECT_EQ(domains.maximum_value[domain], lispb::PackedIntegerValue{1000});
    EXPECT_EQ(domains.named_codes[domain].size(), 1U);
    auto const& layout{graph.bit_layout(status)};
    ASSERT_EQ(layout.placements.size(), 1U);
    EXPECT_EQ(layout.placements[0].type, health);
    EXPECT_EQ(layout.placements[0].bits, 12U);
    EXPECT_EQ(cpp::storage_bits(layout), 16U);
}

TEST(SemanticTypeGraph, RetainsPackedPhysicalOrdering) {
    TestContext ctx;
    auto const manifest{lispb::cpp::parse_ok(ctx, R"(
(packed-record Header :bits 32 :bit-order msb-first
          (member kind @U8))

(export-cpp (header "Wire.h" Header))
)")};
    auto const graph{cpp::resolve_ok(ctx, manifest)};
    auto const header{*lispb::cpp::find_test_type(ctx.strings, graph, "Header")};
    EXPECT_EQ(ctx.declarations.records.bit_order[header.declaration()],
              lispb::LanguageKeyword::msb_first);
    ASSERT_EQ(graph.bit_layout(header).placements.size(), 1U);
    EXPECT_EQ(graph.bit_layout(header).placements[0].offset, 24U);
}

TEST(SemanticTypeGraph, ResolvesNestedSoaThroughRegisteredCrossModuleType) {
    TestContext ctx;
    auto const manifest{lispb::cpp::parse_ok(ctx,
                                             R"(
(table Child (column values @Real))

(export-cpp (header "First.h" (namespace first Child)))
        (table Parent
 (column child @Child)
            (function first @Real :const true
 :body #cpp{return $column(child.values)[0];}cpp#))

(export-cpp (header "Second.h" (namespace second Parent)))
)")};
    auto const graph{cpp::resolve_ok(ctx, manifest)};
    auto const child{lispb::cpp::find_test_type(ctx.strings, graph, "Child").value()};
    auto const parent{lispb::cpp::find_test_type(ctx.strings, graph, "Parent").value()};
    auto const columns{graph.definitions().soas.columns_of(parent)};
    ASSERT_EQ(columns.size(), 1);
    auto const& members{graph.definitions().soa_columns};
    auto const row{columns.front()};
    EXPECT_EQ(graph.type(members.semantic_type[row]), child);
}

TEST(SemanticTypeGraph, OrdersSoaColumnRelationshipTargetBeforeUser) {
    TestContext ctx;
    auto const manifest{lispb::cpp::parse_ok(ctx, R"(
(table Target (column values @Real))
          (table User
            (column identifiers @U32 (relation index_into @Target)))

(export-cpp (header "Tables.h" User Target))
)")};

    auto const graph{cpp::resolve_ok(ctx, manifest)};
    auto const& soas{graph.definitions().soas};
    auto const& soa_columns{graph.definitions().soa_columns};
    auto const target{lispb::cpp::find_test_type(ctx.strings, graph, "Target")};
    auto const user{lispb::cpp::find_test_type(ctx.strings, graph, "User")};
    ASSERT_TRUE(target.has_value());
    ASSERT_TRUE(user.has_value());
    auto const columns{soas.columns_of(*user)};
    ASSERT_EQ(columns.size(), 1U);
    auto const related{soa_columns.relationship[columns.front()]};
    ASSERT_TRUE(is_valid(related));
    EXPECT_EQ(graph.type(related), *target);

    auto const order{cpp::export_ok(ctx, manifest, graph).order.at(manifest.modules.front())};
    ASSERT_EQ(order.size(), 2U);
    EXPECT_EQ(order.front(), target->declaration());
    EXPECT_EQ(order.back(), user->declaration());
}

TEST(SemanticTypeGraph, OrdersFixedArrayElementAndRelationshipTargetBeforeRecord) {
    TestContext ctx;
    auto const manifest{lispb::cpp::parse_ok(ctx, R"(
(record Position (member x @Real))
          (record Table (member value @Real))
          (record Path
            (member points @Position :count 8 (relation member_of @Table)))

(export-cpp (header "Records.h" Path Position Table))
)")};

    auto const graph{cpp::resolve_ok(ctx, manifest)};
    auto const& records{graph.definitions().records};
    auto const& record_members{graph.definitions().children};
    auto const position{lispb::cpp::find_test_type(ctx.strings, graph, "Position")};
    auto const table{lispb::cpp::find_test_type(ctx.strings, graph, "Table")};
    auto const path{lispb::cpp::find_test_type(ctx.strings, graph, "Path")};
    ASSERT_TRUE(position.has_value());
    ASSERT_TRUE(table.has_value());
    ASSERT_TRUE(path.has_value());
    auto const members{records.members_of(*path)};
    ASSERT_EQ(members.size(), 1U);
    EXPECT_EQ(graph.type(record_members.semantic_type[members[0]]), *position);
    EXPECT_EQ(record_members.count[members[0]], 8);
    auto const related{record_members.relationship[members.front()]};
    ASSERT_TRUE(is_valid(related));
    EXPECT_EQ(graph.type(related), *table);

    auto const order{cpp::export_ok(ctx, manifest, graph).order.at(manifest.modules.front())};
    ASSERT_EQ(order.size(), 3U);
    EXPECT_EQ(order.back(), path->declaration());
}

TEST(SemanticTypeGraph, RejectsDirectAndIndirectByValueRecordCycles) {
    for (auto const source : {
             R"(
(record Record (member self @Record))

(export-cpp (header "Records.h" Record))
)",
             R"(
(record First (member second @Second))
              (record Second (member first @First))

(export-cpp (header "Records.h" First Second))
)",
         }) {
        SCOPED_TRACE(source);
        TestContext ctx;
        auto const manifest{lispb::cpp::parse_ok(ctx, source)};
        EXPECT_FALSE(resolve_type_graph(ctx.diagnostics, manifest));
    }
}

TEST(SemanticTypeGraph, PointerSelfReferenceIsNotByValueRecursion) {
    TestContext ctx;
    auto const manifest{lispb::cpp::parse_ok(ctx, R"(
(record Node
            (member next (type-ref @Node :form pointer)))

(export-cpp (header "Records.h" Node))
)")};

    EXPECT_TRUE(resolve_type_graph(ctx.diagnostics, manifest));
}

TEST(SemanticTypeGraph, LayoutIsIndependentOfExport) {
    for (auto projection : {"",
                            R"((export-cpp (map Count "NativeCount")))",
                            R"((export-cpp (map Count "other::Count")))"}) {
        TestContext ctx;
        auto const file{ctx.sources.add("layout.lispb", std::string{R"(
(integer-scalar Count :bit-width 5)
(packed-record Frame (member count @Count) (member ready bool))
)"} + projection)};
        auto const manifest{require_success(ctx.diagnostics, analyze_module_source(ctx, file))};
        auto const graph{cpp::resolve_ok(ctx, manifest)};
        auto const& layout{graph.bit_layout(*cpp::find_test_type(ctx.strings, graph, "Frame"))};
        ASSERT_EQ(layout.placements.size(), 2U);
        EXPECT_EQ(layout.encoded_bits, 6U);
        EXPECT_EQ(layout.placements.back().type, TypeId::boolean());
    }
}

TEST(SemanticTypeGraph, ExternalSpellingCannotSupplyPackedWidth) {
    TestContext ctx;
    auto const manifest{cpp::parse_ok(ctx, R"(
(external-type Byte)
(export-cpp (map Byte "std::uint8_t"))
(packed-record Value (member byte @Byte))
)")};
    EXPECT_FALSE(resolve_type_graph(ctx.diagnostics, manifest));
}

TEST(SemanticTypeGraph, RejectsInvalidPackedDefaultsAcrossEncodings) {
    for (auto const body : {"(member value @U8 :default -1)",
                            "(member value @I8 :default 255)",
                            "(member value @Signed :default 255)",
                            "(member value @Unsigned :default -1)",
                            "(member value @Child :default 1)",
                            "(member value @Health :default 999)"}) {
        SCOPED_TRACE(body);
        TestContext ctx;
        auto const source{std::string{R"((export-cpp (header "Values.h" Value))
          (integer-scalar Health :bit-width 8 :minimum 0 :maximum 100
            (code Absent :value 255 :sentinel true))
          (integer-scalar Signed :signed true :bit-width 8)
          (integer-scalar Unsigned :signed false :bit-width 8)
          (integer-scalar SignedHealth :signed true :bit-width 8 :minimum -100 :maximum 100
            (code Absent :value -127 :sentinel true))
          (record Child (member value @Health))
          (packed-record Value )"} +
                          body + ")"};
        auto const manifest{lispb::cpp::parse_ok(ctx, source)};
        EXPECT_FALSE(resolve_type_graph(ctx.diagnostics, manifest));
    }
}

TEST(SemanticTypeGraph, AcceptsValidPackedSignedDefaults) {
    TestContext ctx;
    auto const manifest{lispb::cpp::parse_ok(ctx, R"(
(integer-scalar Health :bit-width 8 :minimum 0 :maximum 100
          (code Absent :value 255 :sentinel true))
        (integer-scalar SignedHealth :signed true :bit-width 8 :minimum -100 :maximum 100
          (code Absent :value -128 :sentinel true))
        (integer-scalar Signed :signed true :bit-width 8)
        (packed-record Value
          (member signed_value @Signed :default -1))

(export-cpp (header "Values.h" Value))
)")};
    auto const graph{cpp::resolve_ok(ctx, manifest)};
    auto const type{*lispb::cpp::find_test_type(ctx.strings, graph, "Value")};
    EXPECT_TRUE(graph.bit_layout(type).default_raw_value.has_value());
}

TEST(SemanticTypeGraph, RejectsSignedEnumProjectionInPackedRecord) {
    TestContext ctx;
    auto const manifest{lispb::cpp::parse_ok(ctx, R"(
(enum Kind :signed true :bit-width 8 (value First) (value Second))
        (packed-record Value (member kind @Kind))

(export-cpp (header "Values.h" Kind Value))
)")};
    EXPECT_TRUE(resolve_type_graph(ctx.diagnostics, manifest));
    EXPECT_FALSE(cpp::resolve_test_graph(ctx, manifest));
}

TEST(SemanticTypeGraph, RejectsDuplicateDeclaredIdentities) {
    TestContext ctx;
    auto const manifest{cpp::parse_test_manifest(
        ctx, R"((enum Run-Mode (value Value)) (enum Run_Mode (value Value)))")};
    ASSERT_FALSE(manifest);
    EXPECT_EQ(ctx.diagnostics.kind(manifest.error()), DiagnosticKind::duplicate_binding);
}
TEST(SemanticTypeGraph, RejectsUnboundAndNativeTypeNames) {
    for (auto source : {"(record Mode (member value @missing))",
                        "(table Values (column items ExternalValue))",
                        R"((record Value (function run "std::string")))",
                        R"((export-cpp (map Missing "Native")))"}) {
        TestContext ctx;
        EXPECT_FALSE(cpp::parse_test_manifest(ctx, source)) << source;
    }
}

TEST(SemanticTypeGraph, SoaOwnerUsesItsLogicalIdentity) {
    TestContext ctx;
    auto& semantic_strings{ctx.strings};
    auto const manifest{lispb::cpp::parse_ok(ctx,
                                             R"(
(external-type Row) (export-cpp (map Row "Row"))
(table LogicalRows :equivalent-type @Row (column values @Real))
 (record Reference (member owner (type-ref @LogicalRows :form pointer)))

(export-cpp (header "Model.h" (namespace model LogicalRows Reference)))
)")};
    auto const graph{cpp::resolve_ok(ctx, manifest)};
    auto const& soas{graph.definitions().soas};
    auto const& record_members{graph.definitions().children};
    auto const& records{graph.definitions().records};
    auto const id{lispb::cpp::find_test_type(ctx.strings, graph, "LogicalRows")};
    ASSERT_TRUE(id);
    EXPECT_EQ(cpp::test_text(semantic_strings, graph.name(*id)), "LogicalRows");
    EXPECT_EQ(cpp::test_text(semantic_strings, cpp::export_ok(ctx, manifest, graph).spelling(*id)),
              "model::LogicalRows");
    ASSERT_TRUE(is_valid(soas.equivalent_type[*id]));
    EXPECT_EQ(cpp::test_text(semantic_strings, graph.name(graph.type(soas.equivalent_type[*id]))),
              "Row");
    auto const reference{*cpp::find_test_type(ctx.strings, graph, "Reference")};
    EXPECT_EQ(graph.type(record_members.semantic_type[records.members_of(reference).front()]), *id);
    EXPECT_EQ(ctx.types.spelling(
                  cpp::export_ok(ctx, manifest, graph)
                      .uses[record_members.semantic_type[records.members_of(reference).front()]]),
              "model::LogicalRows*");
}

} // namespace
} // namespace lispb
