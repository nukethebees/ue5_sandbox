#include "schema_sources.h"
#include "test_context.h"
#include "test_utilities.h"

#include <lispb/cpp/indices.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/project.h>
#include <lispb/project_loader.h>
#include <lispb/schema.h>
#include <lispb/schema/child_occurrences.h>
#include <lispb/schema/declarations/child_occurrences.h>
#include <lispb/schema/declarations/declaration_handle.h>
#include <lispb/schema/declarations/enum_schemas.h>
#include <lispb/schema/declarations/enumerator_schemas.h>
#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/declarations/manifest.h>
#include <lispb/schema/declarations/output_groups.h>
#include <lispb/schema/declarations/packed_integer_value.h>
#include <lispb/schema/declarations/packed_named_code_schemas.h>
#include <lispb/schema/declarations/physical_type_form.h>
#include <lispb/schema/declarations/record_schemas.h>
#include <lispb/schema/declarations/type_refs.h>
#include <lispb/schema/enum_domains.h>
#include <lispb/schema/enum_signedness.h>
#include <lispb/schema/enum_types.h>
#include <lispb/schema/indices.h>
#include <lispb/schema/integer_scalar_types.h>
#include <lispb/schema/record_types.h>
#include <lispb/schema/soa_columns.h>
#include <lispb/schema/soa_types.h>
#include <lispb/schema/type_graph.h>
#include <lispb/schema/type_origin.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <ranges>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace lispb::schema {
namespace {

TEST(SemanticTypeGraph, ResolvesProductionProject) {
    TestContext compiler;
    auto const project_root{
        std::filesystem::path{IOJ_CODEGEN_SOURCE_DIR}.parent_path().parent_path()};
    auto const project{load_project(compiler.diagnostics,
                                    compiler.sources,
                                    compiler.expansions,
                                    project_root / "lispb/project.lispb")
                           .value()};
    auto const graph{
        resolve_test_project(compiler, project, *project.find_module("sandbox-code")).value()};
    ASSERT_FALSE(std::ranges::empty(graph.types()));
    for (auto const type : graph.types()) {
        if (graph.origin(type) == TypeOrigin::declaration) {
            EXPECT_EQ(graph.declared(graph.source_declaration(type)), type);
        }
    }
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
    auto const& enums{graph.definitions().enums};
    auto const state{lispb::cpp::find_test_type(graph, "State")};
    ASSERT_TRUE(state.has_value());
    auto const& type{graph.definition(*state)};
    EXPECT_EQ(enums.bit_width[type], 3);
    EXPECT_EQ(graph.enum_domains().signedness[enums.domain[type]], EnumSignedness::unsigned_);
    ASSERT_EQ(graph.enum_domains().values(enums.domain[type]).size(), 2U);
    EXPECT_FALSE(graph.declarations()
                     .enumerators.sentinel[graph.enum_domains().values(enums.domain[type])[0]]);
    EXPECT_TRUE(graph.declarations()
                    .enumerators.sentinel[graph.enum_domains().values(enums.domain[type])[1]]);
    EXPECT_NE(graph.enum_domains().count_value[enums.domain[type]],
              graph.enum_domains().values(enums.domain[type])[1]);
}

TEST(SemanticTypeGraph, FindsContiguousEnumValidationRangesWithoutChangingCodes) {
    auto const check = [](std::string_view body,
                          std::optional<ioj::MinMax<std::uint64_t>> expected) {
        SCOPED_TRACE(body);
        TestContext ctx;
        auto const source{std::string{"(enum State "} + std::string{body} + ")"};
        auto const manifest{lispb::cpp::parse_ok(ctx, source)};
        auto const& declarations{ctx.declarations};
        auto const enumeration{
            declarations.items(declarations.output_groups.declarations[manifest.modules.front()])
                .front()};
        auto const graph{cpp::resolve_ok(ctx, manifest)};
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

TEST(SemanticTypeGraph, KeepsDerivedEnumBackingOutOfSemanticDependencies) {
    TestContext ctx;
    auto const manifest{lispb::cpp::parse_ok(ctx, R"(
(enum State :bit-width 3 :signed false
            (value Idle :value 0)
            (value Active :value 7))

(export-cpp (header "States.h" State))
)")};
    auto const graph{cpp::resolve_ok(ctx, manifest)};
    auto const state{lispb::cpp::find_test_type(graph, "State")};
    ASSERT_TRUE(state.has_value());
    EXPECT_TRUE(graph.dependencies_of(*state).empty());
}

TEST(SemanticTypeGraph, ResolvesStandaloneIntegerScalarWithoutPhysicalFacts) {
    TestContext ctx;
    auto const& declarations{ctx.declarations};
    auto const manifest{lispb::cpp::parse_ok(ctx, R"(
(integer-scalar DamageReason :signed false :minimum 0 :maximum 10
            (code Unknown :value 0)
            (code Invalid :value 15 :sentinel true)
            (relation offset_into project::EntityTable :unit bytes))
          (integer-scalar EntityTable :signed false :minimum 0 :maximum 1023 :bit-width 10)
)")};
    auto const graph{cpp::resolve_ok(ctx, manifest)};
    auto const scalar_id{lispb::cpp::find_test_type(graph, "DamageReason")};
    ASSERT_TRUE(scalar_id.has_value());
    auto const& node{*scalar_id};
    EXPECT_EQ(cpp::test_text(ctx.strings, graph.namespace_name(node)), "project");
    auto const scalar{graph.definition(node).kind() == TypeDefinitionKind::integer_scalar
                          ? std::optional{graph.definition(node)}
                          : std::nullopt};
    ASSERT_TRUE(scalar.has_value());
    auto const& scalars{graph.definitions().integer_scalars};
    auto const relationship{scalars.relationship[*scalar]};
    auto const& occurrences{graph.occurrences()};

    auto const& domains{graph.declarations().integer_domains};
    auto const domain{scalars.domain[*scalar]};
    EXPECT_FALSE(domains.signedness[domain]);
    EXPECT_EQ(domains.minimum_value[domain], lispb::PackedIntegerValue{0});
    EXPECT_EQ(domains.maximum_value[domain], lispb::PackedIntegerValue{10});
    EXPECT_EQ(domains.bit_width[domain].get(), 4U);
    ASSERT_EQ(domains.named_codes[domain].size(), 2U);
    EXPECT_TRUE(declarations.packed_named_codes
                    .sentinel[declarations.items(domains.named_codes[domain])[1]]);
    ASSERT_TRUE(lispb::schema::is_valid(relationship));
    auto const target{lispb::cpp::find_test_type(graph, "EntityTable")};
    ASSERT_TRUE(target.has_value());
    EXPECT_EQ(occurrences.type[relationship], *target);
    ASSERT_EQ(graph.dependencies_of(*scalar_id).size(), 1U);
    EXPECT_EQ(graph.dependencies_of(*scalar_id).front(), *target);
}

TEST(SemanticTypeGraph, RejectsIntegerScalarRelationshipToExternalLeaf) {
    TestContext ctx;
    auto const manifest{lispb::cpp::parse_ok(ctx,
                                             R"(
(export-cpp (map external_table "project::ExternalTable"))
        (integer-scalar EntityIndex :signed false :minimum 0 :maximum 1023 :bit-width 10
 (relation index_into @external_table))
)")};
    EXPECT_FALSE(resolve_type_graph(ctx.diagnostics, manifest));
}

TEST(SemanticTypeGraph, ResolvesPackedIntegerScalarDomainAndDependency) {
    TestContext ctx;
    auto const manifest{lispb::cpp::parse_ok(ctx, R"(
(integer-scalar Health :minimum 0 :maximum 1000
          (code Invalid :value 4095 :sentinel true))
      (packed-record Status (member health @Health))

(export-cpp (header "Packed.h" (namespace project Status)))
)")};
    auto const graph{cpp::resolve_ok(ctx, manifest)};
    auto const health{*lispb::cpp::find_test_type(graph, "Health")};
    auto const status{*lispb::cpp::find_test_type(graph, "Status")};
    auto const& scalars{graph.definitions().integer_scalars};
    auto const scalar{graph.definition(health)};
    auto const& domains{graph.declarations().integer_domains};
    auto const domain{scalars.domain[scalar]};
    EXPECT_EQ(domains.bit_width[domain].get(), 12U);
    EXPECT_EQ(domains.minimum_value[domain], lispb::PackedIntegerValue{0});
    EXPECT_EQ(domains.maximum_value[domain], lispb::PackedIntegerValue{1000});
    EXPECT_EQ(domains.named_codes[domain].size(), 1U);
    auto const& layout{graph.bit_layout(status)};
    ASSERT_EQ(layout.placements.size(), 1U);
    EXPECT_EQ(layout.placements[0].type, health);
    EXPECT_EQ(layout.placements[0].bits, 12U);
    EXPECT_EQ(layout.storage_bits, 16U);
    lispb::cpp::expect_dependency_edge(graph, status, health);
}

TEST(SemanticTypeGraph, RetainsPackedPhysicalOrdering) {
    TestContext ctx;
    auto const manifest{lispb::cpp::parse_ok(ctx, R"(
(packed-record Header :bits 32 :bit-order msb-first
          (member kind std::uint8_t))

(export-cpp (header "Wire.h" Header))
)")};
    auto const graph{cpp::resolve_ok(ctx, manifest)};
    auto const header{*lispb::cpp::find_test_type(graph, "Header")};
    auto const& records{graph.definitions().records};
    auto const row{graph.definition(header)};
    EXPECT_EQ(records.bit_order[row], lispb::LanguageKeyword::msb_first);
    ASSERT_EQ(graph.bit_layout(header).placements.size(), 1U);
    EXPECT_EQ(graph.bit_layout(header).placements[0].offset, 24U);
}

TEST(SemanticTypeGraph, ResolvesNestedSoaThroughRegisteredCrossModuleType) {
    TestContext ctx;
    auto const manifest{lispb::cpp::parse_ok(ctx,
                                             R"(
(table Child (column values float))

(export-cpp (header "First.h" (namespace first Child)))
        (table Parent
 (column child @Child)
            (function first float :const true
 :body #cpp{return $column(child.values)[0];}cpp#))

(export-cpp (header "Second.h" (namespace second Parent)))
)")};
    auto const graph{cpp::resolve_ok(ctx, manifest)};
    auto const child{lispb::cpp::find_test_type(graph, "Child").value()};
    auto const parent{lispb::cpp::find_test_type(graph, "Parent").value()};
    auto const columns{graph.definitions().soas.columns_of(graph.definition(parent))};
    ASSERT_EQ(columns.size(), 1);
    auto const& members{graph.definitions().soa_columns};
    auto const row{columns.front()};
    auto const& occurrences{graph.occurrences()};
    EXPECT_EQ(occurrences.type[members.semantic_type[row]], child);
}

TEST(SemanticTypeGraph, ResolvesSoaColumnRelationshipsAndDependencies) {
    TestContext ctx;
    auto const manifest{lispb::cpp::parse_ok(ctx, R"(
(table Target (column values float))
          (table User
            (column identifiers std::uint32_t (relation index_into Target)))

(export-cpp (header "Tables.h" Target User))
)")};

    auto const graph{cpp::resolve_ok(ctx, manifest)};
    auto const& soas{graph.definitions().soas};
    auto const& soa_columns{graph.definitions().soa_columns};
    auto const& occurrences{graph.occurrences()};
    auto const target{lispb::cpp::find_test_type(graph, "Target")};
    auto const user{lispb::cpp::find_test_type(graph, "User")};
    ASSERT_TRUE(target.has_value());
    ASSERT_TRUE(user.has_value());
    auto const& soa{graph.definition(*user)};
    ASSERT_EQ(soas.columns_of(soa).size(), 1U);
    auto const related{soa_columns.relationship[soas.columns_of(soa).front()]};
    ASSERT_TRUE(lispb::schema::is_valid(related));
    EXPECT_EQ(occurrences.type[related], *target);
    lispb::cpp::expect_dependency_edge(graph, *user, *target);
}

TEST(SemanticTypeGraph, ResolvesRecordMembersFixedArraysAndDependencies) {
    TestContext ctx;
    auto const manifest{lispb::cpp::parse_ok(ctx, R"(
(record Position (member x float))
          (record Table (member value float))
          (record Path
            (member points Position :count 8 (relation member_of Table)))

(export-cpp (header "Records.h" Position Table Path))
)")};

    auto const graph{cpp::resolve_ok(ctx, manifest)};
    auto const& records{graph.definitions().records};
    auto const& record_members{graph.definitions().children};
    auto const& occurrences{graph.occurrences()};
    auto const position{lispb::cpp::find_test_type(graph, "Position")};
    auto const table{lispb::cpp::find_test_type(graph, "Table")};
    auto const path{lispb::cpp::find_test_type(graph, "Path")};
    ASSERT_TRUE(position.has_value());
    ASSERT_TRUE(table.has_value());
    ASSERT_TRUE(path.has_value());
    auto const& record{graph.definition(*path)};
    ASSERT_EQ(records.members_of(record).size(), 1U);
    EXPECT_EQ(occurrences.type[record_members.semantic_type[records.members_of(record)[0]]],
              *position);
    EXPECT_EQ(record_members.count[records.members_of(record)[0]], 8);
    auto const related{record_members.relationship[records.members_of(record).front()]};
    ASSERT_TRUE(lispb::schema::is_valid(related));
    EXPECT_EQ(occurrences.type[related], *table);
    lispb::cpp::expect_dependency_edge(graph, *path, *position);
    lispb::cpp::expect_dependency_edge(graph, *path, *table);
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
        auto const manifest{lispb::cpp::parse_ok(ctx, source)};
        EXPECT_FALSE(resolve_type_graph(ctx.diagnostics, manifest));
    }
}

TEST(SemanticTypeGraph, PointerSelfReferenceIsNotByValueRecursion) {
    TestContext ctx;
    auto const manifest{lispb::cpp::parse_ok(ctx, R"(
(record Node
            (member next (type-ref Node :suffix "*")))

(export-cpp (header "Records.h" Node))
)")};

    EXPECT_TRUE(resolve_type_graph(ctx.diagnostics, manifest));
}

TEST(SemanticTypeGraph, ClassifiesBoundedUsesWithoutDiscardingSpelling) {
    TestContext ctx;
    auto resolve =
        [&](std::string_view name, std::string_view suffix, std::string_view nested = {}) {
            auto& refs{ctx.declarations.type_refs};
            auto const ref{lispb::cpp::make_test_type_ref(ctx, name)};
            refs.suffix[ref] = ctx.strings.intern(suffix);
            if (!nested.empty()) {
                refs.nested[ref] = ctx.strings.intern(nested);
            }
            return lispb::resolve_type_use(ctx.diagnostics, ref, ctx.declarations).value();
        };
    auto const pointer{resolve("float", " const* const*")};
    EXPECT_EQ(ctx.declarations.cpp_types.spelling(pointer.cpp_type), "float const* const*");
    EXPECT_EQ(pointer.physical.form, lispb::PhysicalTypeForm::object_pointer);
    EXPECT_EQ(ctx.strings.view(pointer.physical.object_spelling), "float");
    EXPECT_TRUE(pointer.physical.flags.names_semantic_type());
    EXPECT_FALSE(pointer.physical.flags.cv_qualified());
    EXPECT_FALSE(pointer.physical.contains_value());
    auto const value{resolve("float", " const")};
    EXPECT_TRUE(value.physical.contains_value());
    EXPECT_TRUE(value.physical.flags.cv_qualified());
    for (auto const suffix : {"&", "&&", "* const&"}) {
        auto const reference{resolve("float", suffix)};
        EXPECT_FALSE(reference.physical.contains_value());
        EXPECT_NE(reference.physical.form, lispb::PhysicalTypeForm::value);
    }
    for (auto const suffix : {"[4]", "(*)()", " Owner::*", "*[]"}) {
        auto const unsupported{resolve("float", suffix)};
        EXPECT_EQ(unsupported.physical.form, lispb::PhysicalTypeForm::unsupported) << suffix;
        EXPECT_FALSE(
            lispb::physical_type_diagnostic(ctx.declarations.cpp_types, unsupported.cpp_type)
                .empty());
    }
    auto const nested{resolve("Owner", "", "Inner")};
    EXPECT_EQ(ctx.strings.view(nested.physical.object_spelling), "Owner::Inner");
    EXPECT_FALSE(nested.physical.contains_value());
}

TEST(SemanticTypeGraph, RejectsInvalidPackedDefaultsAcrossEncodings) {
    for (auto const body : {"(member value std::uint8_t :default -1)",
                            "(member value std::int8_t :default 255)",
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
    auto const type{*lispb::cpp::find_test_type(graph, "Value")};
    EXPECT_TRUE(graph.bit_layout(type).default_raw_value.has_value());
}

TEST(SemanticTypeGraph, RejectsSignedEnumProjectionInPackedRecord) {
    TestContext ctx;
    auto const manifest{lispb::cpp::parse_ok(ctx, R"(
(enum Kind :signed true :bit-width 8 (value First) (value Second))
        (packed-record Value (member kind @Kind))

(export-cpp (header "Values.h" Kind Value))
)")};
    EXPECT_FALSE(resolve_type_graph(ctx.diagnostics, manifest));
}

TEST(SemanticTypeGraph, RejectsDuplicateDeclaredIdentities) {
    TestContext ctx;
    auto const manifest{
        cpp::parse_ok(ctx, R"((enum Run-Mode (value Value)) (enum Run_Mode (value Value)))")};
    auto graph{resolve_type_graph(ctx.diagnostics, manifest)};
    ASSERT_FALSE(graph);
    EXPECT_EQ(ctx.diagnostics.kind(graph.error()), DiagnosticKind::duplicate_declaration_name);
}
TEST(SemanticTypeGraph, RejectsUnresolvedRegisteredReferences) {
    TestContext ctx;
    auto const manifest{lispb::cpp::parse_ok(ctx, R"(
(record Mode (member value @missing))

(export-cpp (header "Mode.h" Mode))
)")};
    EXPECT_FALSE(resolve_type_graph(ctx.diagnostics, manifest));
}

TEST(SemanticTypeGraph, TreatsRawCppSpellingsAsExplicitExternalLeaves) {
    TestContext ctx;
    auto const manifest{lispb::cpp::parse_ok(ctx, R"(
(table Values (column items ExternalValue))

(export-cpp (header "Values.h" Values))
)")};
    auto const graph{cpp::resolve_ok(ctx, manifest)};
    auto const& soas{graph.definitions().soas};
    auto const& soa_columns{graph.definitions().soa_columns};
    auto const& occurrences{graph.occurrences()};
    auto const values{lispb::cpp::find_test_type(graph, "Values")};
    ASSERT_TRUE(values.has_value());
    auto const& soa{graph.definition(*values)};
    ASSERT_EQ(soas.columns_of(soa).size(), 1U);
    EXPECT_EQ(
        graph.origin(occurrences.type[soa_columns.semantic_type[soas.columns_of(soa).front()]]),
        TypeOrigin::cpp_spelling);
}

TEST(SemanticTypeGraph, SoaOwnerUsesItsLogicalIdentity) {
    TestContext ctx;
    auto& semantic_strings{ctx.strings};
    auto const manifest{lispb::cpp::parse_ok(ctx,
                                             R"(
(table LogicalRows :equivalent-type Row (column values float))
 (record Reference (member owner (type-ref LogicalRows :suffix "*")))

(export-cpp (header "Model.h" (namespace model LogicalRows Reference)))
)")};
    auto const graph{cpp::resolve_ok(ctx, manifest)};
    auto const& soas{graph.definitions().soas};
    auto const& record_members{graph.definitions().children};
    auto const& records{graph.definitions().records};
    auto const& occurrences{graph.occurrences()};
    auto const id{lispb::cpp::find_test_type(graph, "LogicalRows")};
    ASSERT_TRUE(id);
    EXPECT_EQ(cpp::test_text(semantic_strings, graph.name(*id)), "LogicalRows");
    EXPECT_EQ(cpp::test_text(semantic_strings, graph.cpp_spelling(*id)), "model::LogicalRows");
    EXPECT_EQ(graph
                  .find_reference(ctx.diagnostics,
                                  lispb::cpp::make_test_type_ref(ctx, "LogicalRows"),
                                  manifest.modules.front())
                  .value(),
              id);
    auto const& soa{graph.definition(*id)};
    ASSERT_TRUE(lispb::schema::is_valid(soas.equivalent_type[soa]));
    EXPECT_EQ(
        cpp::test_text(semantic_strings, graph.name(occurrences.type[soas.equivalent_type[soa]])),
        "Row");
    auto const& reference{graph.definition(*lispb::cpp::find_test_type(graph, "Reference"))};
    EXPECT_EQ(occurrences.type[record_members.semantic_type[records.members_of(reference).front()]],
              *id);
    EXPECT_EQ(
        ctx.declarations.cpp_types.spelling(
            occurrences
                .cpp_type[record_members.semantic_type[records.members_of(reference).front()]]),
        "model::LogicalRows*");
}

} // namespace
} // namespace lispb::schema
