#include "test_utilities.h"

#include <codegen/ast/indices.h>
#include <codegen/schema.h>
#include <codegen/schema/child_occurrences.h>
#include <codegen/schema/declaration_handle.h>
#include <codegen/schema/enum_schemas.h>
#include <codegen/schema/enumerator_schemas.h>
#include <codegen/schema/fixed_point_rounding.h>
#include <codegen/schema/indices.h>
#include <codegen/schema/manifest.h>
#include <codegen/schema/module_handle.h>
#include <codegen/schema/normal_module_schemas.h>
#include <codegen/schema/packed_bit_order.h>
#include <codegen/schema/packed_field_kind.h>
#include <codegen/schema/packed_integer_value.h>
#include <codegen/schema/packed_named_code_schemas.h>
#include <codegen/schema/physical_type_form.h>
#include <codegen/schema/record_schemas.h>
#include <codegen/schema/soa_member_kind.h>
#include <codegen/schema/type_refs.h>
#include <codegen/source_loader.h>
#include <lispb/compiler_storage.h>
#include <lispb/indices.h>
#include <lispb/project.h>
#include <lispb/project_loader.h>
#include <lispb/schema/child_occurrences.h>
#include <lispb/schema/enum_types.h>
#include <lispb/schema/fixed_point_types.h>
#include <lispb/schema/indices.h>
#include <lispb/schema/integer_scalar_types.h>
#include <lispb/schema/integer_varint_types.h>
#include <lispb/schema/linear_quantized_types.h>
#include <lispb/schema/mini_float_types.h>
#include <lispb/schema/optional_presence_bit_types.h>
#include <lispb/schema/optional_sentinel_types.h>
#include <lispb/schema/record_types.h>
#include <lispb/schema/soa_columns.h>
#include <lispb/schema/soa_types.h>
#include <lispb/schema/type_graph.h>
#include <lispb/schema/type_origin.h>
#include <lispb/schema/union_types.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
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

template <typename Id>
auto text(CompilerStorage const& storage, Id id) -> std::string_view {
    return storage.strings.view(id);
}
template <typename Id>
auto text(CompilerStorage const& storage, std::optional<Id> id) -> std::optional<std::string_view> {
    return id ? std::optional{storage.strings.view(*id)} : std::nullopt;
}

auto production_graph(CompilerStorage& storage) -> TypeGraph {
    auto const project_root{
        std::filesystem::path{IOJ_CODEGEN_SOURCE_DIR}.parent_path().parent_path()};
    auto const project{lispb::load_project(storage.syntax, project_root / "lispb/project.lispb")};
    auto const target{*project.find_target("sandbox-code")};
    auto const project_sources{project.sources(target)};
    std::vector<std::filesystem::path> sources;
    sources.reserve(project_sources.size());
    for (auto const& source : project_sources) {
        sources.push_back(project.root / source);
    }
    auto manifest{
        lispb::codegen::load_sources(storage, project.root / project.types(target), sources)};
    return resolve_type_graph(manifest);
}

TEST(SemanticTypeGraph, ResolvesProductionProject) {
    lispb::codegen::CompilerTestContext ctx;
    auto const graph{production_graph(ctx.storage)};
    ASSERT_FALSE(std::ranges::empty(graph.types()));
    for (auto const type : graph.types()) {
        if (graph.origin(type) == TypeOrigin::declaration) {
            EXPECT_EQ(graph.find_declared(graph.module(type), graph.name(type)), type);
        }
    }
}

TEST(SemanticTypeGraph, PreservesExplicitEnumSemanticWidth) {
    lispb::codegen::CompilerTestContext ctx;
    auto const manifest{codegen::parse_test_manifest(ctx, R"(
        (module states :header "States.h"
          (enum State std::uint8_t :bit-width 3 :signed false
            (value Idle :value 0)
            (value Active :value 7 :sentinel true)
            (projections (cpp)))))")};
    auto const graph{resolve_type_graph(manifest)};
    auto const& enums{graph.definitions().enums};
    auto const state{lispb::codegen::find_test_type(graph, "states", "State")};
    ASSERT_TRUE(state.has_value());
    auto const& type{graph.definition(*state)};
    EXPECT_EQ(enums.bit_width[enums.index(type)], 3);
    EXPECT_EQ(enums.signedness[enums.index(type)], EnumSignedness::unsigned_);
    ASSERT_EQ(graph.enum_domains().values(enums.domain[enums.index(type)]).size(), 2U);
    EXPECT_FALSE(graph.declarations().enumerators.sentinel[graph.declarations().enumerators.index(
        graph.enum_domains().values(enums.domain[enums.index(type)])[0])]);
    EXPECT_TRUE(graph.declarations().enumerators.sentinel[graph.declarations().enumerators.index(
        graph.enum_domains().values(enums.domain[enums.index(type)])[1])]);
    EXPECT_NE(graph.enum_domains()
                  .count_value[graph.enum_domains().index(enums.domain[enums.index(type)])],
              graph.enum_domains().values(enums.domain[enums.index(type)])[1]);
}

TEST(SemanticTypeGraph, FindsContiguousEnumValidationRangesWithoutChangingCodes) {
    auto const check = [](std::string_view body,
                          std::optional<ioj::MinMax<std::uint64_t>> expected) {
        SCOPED_TRACE(body);
        lispb::codegen::CompilerTestContext ctx;
        auto const source{std::string{"(module values :header \"Values.h\" (enum State "} +
                          std::string{body} + "))"};
        auto const manifest{lispb::codegen::parse_test_manifest(ctx, source)};
        auto const& declarations{ctx.storage.declarations};
        auto const enumeration{
            declarations.items(declarations.normal_modules.declarations[manifest.modules.front()])
                .front()};
        auto const domains{lispb::schema::analyze_enum_domains(manifest)};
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
    check(":count COUNT (value First :value 7) (value COUNT :value 8) (value Last :value 8)",
          ioj::MinMax<std::uint64_t>{7, 8});
    check("(value First :value 18446744073709551614) (value Last)",
          ioj::MinMax<std::uint64_t>{18446744073709551614ULL, 18446744073709551615ULL});
    check("(value Last :value 18446744073709551615)",
          ioj::MinMax<std::uint64_t>{18446744073709551615ULL, 18446744073709551615ULL});
    check(":count COUNT (value First) (value COUNT :value EXTERNAL)",
          ioj::MinMax<std::uint64_t>{0, 0});
    check("(value First :value 0) (value Last :value 2)", std::nullopt);
    check("(value First :value -1) (value Last)", std::nullopt);
    check("(value First :value EXTERNAL)", std::nullopt);
    check(":count COUNT (value COUNT)", std::nullopt);
    check("", std::nullopt);
}

TEST(SemanticTypeGraph, KeepsDerivedEnumBackingOutOfSemanticDependencies) {
    lispb::codegen::CompilerTestContext ctx;
    auto const manifest{codegen::parse_test_manifest(ctx, R"(
        (module states :header "States.h"
          (enum State :bit-width 3 :signed false
            (value Idle :value 0)
            (value Active :value 7)
            (projections (cpp)))))")};
    auto const graph{resolve_type_graph(manifest)};
    auto const& enums{graph.definitions().enums};
    auto const state{lispb::codegen::find_test_type(graph, "states", "State")};
    ASSERT_TRUE(state.has_value());
    auto const& type{graph.definition(*state)};
    EXPECT_FALSE(lispb::schema::is_valid(enums.underlying_type[enums.index(type)]));
    EXPECT_TRUE(graph.dependencies_of(*state).empty());
}

TEST(SemanticTypeGraph, ResolvesStandaloneIntegerScalarWithoutPhysicalFacts) {
    lispb::codegen::CompilerTestContext ctx;
    auto& storage{ctx.storage};
    auto const& declarations{storage.declarations};
    auto const manifest{codegen::parse_test_manifest(ctx, R"(
        (module semantic_values :header "SemanticValues.h" :namespace project
          (integer-scalar DamageReason :signed false :minimum 0 :maximum 10 :bit-width auto
            (code Unknown :value 0)
            (code Invalid :value 15 :sentinel true)
            (relation offset_into project::EntityTable :unit bytes))
          (integer-scalar EntityTable :signed false :minimum 0 :maximum 1023 :bit-width 10)))")};
    auto const graph{resolve_type_graph(manifest)};
    auto const scalar_id{lispb::codegen::find_test_type(graph, "semantic_values", "DamageReason")};
    ASSERT_TRUE(scalar_id.has_value());
    auto const& node{*scalar_id};
    EXPECT_EQ(text(storage, graph.namespace_name(node)), "project");
    auto const scalar{graph.definition(node).kind() == TypeDefinitionKind::integer_scalar
                          ? std::optional{graph.definition(node)}
                          : std::nullopt};
    ASSERT_TRUE(scalar.has_value());
    auto const& scalars{graph.definitions().integer_scalars};
    auto const row{scalars.index(*scalar)};
    auto const relationship{scalars.relationship[row]};
    auto const& occurrences{graph.occurrences()};

    EXPECT_FALSE(scalars.signedness[row]);
    EXPECT_EQ(scalars.minimum_value[row], lispb::codegen::PackedIntegerValue{0});
    EXPECT_EQ(scalars.maximum_value[row], lispb::codegen::PackedIntegerValue{10});
    EXPECT_EQ(scalars.bit_width[row], 4U);
    ASSERT_EQ(scalars.named_codes[row].size(), 2U);
    EXPECT_TRUE(
        declarations.packed_named_codes.sentinel[declarations.items(scalars.named_codes[row])[1]]);
    ASSERT_TRUE(lispb::schema::is_valid(relationship));
    auto const target{lispb::codegen::find_test_type(graph, "semantic_values", "EntityTable")};
    ASSERT_TRUE(target.has_value());
    EXPECT_EQ(occurrences.type[relationship], *target);
    ASSERT_EQ(graph.dependencies_of(*scalar_id).size(), 1U);
    EXPECT_EQ(graph.dependencies_of(*scalar_id).front(), *target);
}

TEST(SemanticTypeGraph, RejectsIntegerScalarRelationshipToExternalLeaf) {
    lispb::codegen::CompilerTestContext ctx;
    auto const manifest{codegen::parse_test_manifest(
        ctx,
        R"(
        (module semantic_values :header "SemanticValues.h" :namespace project
          (integer-scalar EntityIndex :signed false :minimum 0 :maximum 1023 :bit-width 10
            (relation index_into @external_table))))",
        {{"external_table", ctx.storage.cpp_types.intern("project::ExternalTable")}})};
    EXPECT_THROW(static_cast<void>(resolve_type_graph(manifest)), std::invalid_argument);
}

TEST(SemanticTypeGraph, ResolvesPhysicalRepresentationsAndDependencies) {
    lispb::codegen::CompilerTestContext ctx;
    auto& storage{ctx.storage};
    auto const manifest{codegen::parse_test_manifest(ctx, R"(
        (module semantic_values :header "SemanticValues.h" :namespace project
          (integer-scalar Health :signed false :minimum 0 :maximum 1000 :bit-width auto
            (code Invalid :value 1023 :sentinel true)))
        (module representations :header "Representations.h" :namespace project
          (linear-quantized HealthQ8 :source project::Health :bits 8 :reserved-codes 1 :clipping clamp)
          (integer-varint HealthVarint :source project::Health :encoding unsigned)
          (fixed-point VelocityQ12_4 :total-bits 16
            :form (binary-point :signed true :fractional-bits 4) :rounding toward-zero)
          (optional-sentinel OptionalHealth :source project::Health :sentinel Invalid)
          (optional-presence-bit PresentHealth :source project::Health)
          (mini-float CompactFloat :sign-bits 1 :exponent-bits 5 :significand-bits 10 :bias 15)))")};
    auto const graph{resolve_type_graph(manifest)};
    auto const& linear_quantized{graph.definitions().linear_quantized};
    auto const& integer_varints{graph.definitions().integer_varints};
    auto const& fixed_points{graph.definitions().fixed_points};
    auto const& optional_sentinels{graph.definitions().optional_sentinels};
    auto const& optional_presence_bits{graph.definitions().optional_presence_bits};
    auto const& mini_floats{graph.definitions().mini_floats};
    auto const& occurrences{graph.occurrences()};
    auto const source{lispb::codegen::find_test_type(graph, "semantic_values", "Health")};
    auto const representation{lispb::codegen::find_test_type(graph, "representations", "HealthQ8")};
    auto const varint{lispb::codegen::find_test_type(graph, "representations", "HealthVarint")};
    auto const fixed_point{
        lispb::codegen::find_test_type(graph, "representations", "VelocityQ12_4")};
    auto const optional{lispb::codegen::find_test_type(graph, "representations", "OptionalHealth")};
    auto const presence{lispb::codegen::find_test_type(graph, "representations", "PresentHealth")};
    auto const mini_float{lispb::codegen::find_test_type(graph, "representations", "CompactFloat")};
    ASSERT_TRUE(source.has_value());
    ASSERT_TRUE(representation.has_value());
    ASSERT_TRUE(varint.has_value());
    ASSERT_TRUE(fixed_point.has_value());
    ASSERT_TRUE(optional.has_value());
    ASSERT_TRUE(presence.has_value());
    ASSERT_TRUE(mini_float.has_value());

    auto const& type{graph.definition(*representation)};
    EXPECT_EQ(
        occurrences.type[occurrences.index(linear_quantized.source[linear_quantized.index(type)])],
        *source);
    EXPECT_EQ(linear_quantized.bit_width[linear_quantized.index(type)], 8U);
    EXPECT_EQ(linear_quantized.reserved_codes[linear_quantized.index(type)], 1U);
    codegen::expect_dependency_edge(graph, *representation, *source);

    auto const& varint_type{graph.definition(*varint)};
    EXPECT_EQ(
        occurrences
            .type[occurrences.index(integer_varints.source[integer_varints.index(varint_type)])],
        *source);
    codegen::expect_dependency_edge(graph, *varint, *source);

    auto const& fixed_point_type{graph.definition(*fixed_point)};
    EXPECT_TRUE(fixed_points.signedness[fixed_points.index(fixed_point_type)]);
    EXPECT_EQ(fixed_points.total_bits[fixed_points.index(fixed_point_type)], 16U);
    EXPECT_EQ(fixed_points.fractional_bits[fixed_points.index(fixed_point_type)], 4U);
    EXPECT_EQ(fixed_points.rounding[fixed_points.index(fixed_point_type)],
              lispb::codegen::FixedPointRounding::toward_zero);
    EXPECT_TRUE(graph.dependencies_of(*fixed_point).empty());

    auto const& optional_type{graph.definition(*optional)};
    EXPECT_EQ(occurrences.type[occurrences.index(
                  optional_sentinels.source[optional_sentinels.index(optional_type)])],
              *source);
    EXPECT_EQ(storage.strings.view(
                  optional_sentinels.sentinel_name[optional_sentinels.index(optional_type)]),
              "Invalid");
    EXPECT_EQ(optional_sentinels.sentinel_value[optional_sentinels.index(optional_type)],
              lispb::codegen::PackedIntegerValue{1023});
    EXPECT_EQ(optional_sentinels.bit_width[optional_sentinels.index(optional_type)], 10U);
    codegen::expect_dependency_edge(graph, *optional, *source);

    auto const& presence_type{graph.definition(*presence)};
    EXPECT_EQ(occurrences.type[occurrences.index(
                  optional_presence_bits.source[optional_presence_bits.index(presence_type)])],
              *source);
    EXPECT_EQ(optional_presence_bits.payload_bits[optional_presence_bits.index(presence_type)],
              10U);
    EXPECT_EQ(optional_presence_bits.encoded_bits[optional_presence_bits.index(presence_type)],
              11U);
    codegen::expect_dependency_edge(graph, *presence, *source);

    auto const& mini_float_type{graph.definition(*mini_float)};
    EXPECT_EQ(mini_floats.sign_bits[mini_floats.index(mini_float_type)], 1U);
    EXPECT_EQ(mini_floats.exponent_bits[mini_floats.index(mini_float_type)], 5U);
    EXPECT_EQ(mini_floats.significand_bits[mini_floats.index(mini_float_type)], 10U);
    EXPECT_TRUE(graph.dependencies_of(*mini_float).empty());
}

TEST(SemanticTypeGraph, ResolvesPackedIntegerScalarDomainAndDependency) {
    lispb::codegen::CompilerTestContext ctx;
    auto const manifest{lispb::codegen::parse_test_manifest(ctx, R"(
      (module domains
        (integer-scalar Health :minimum 0 :maximum 1000
          (code Invalid :value 4095 :sentinel true)))
      (module packed :header "Packed.h" :namespace project
        (record Status :layout packed (member health @domains/Health)
          (projections (cpp)))))")};
    auto const graph{resolve_type_graph(manifest)};
    auto const health{*lispb::codegen::find_test_type(graph, "domains", "Health")};
    auto const status{*lispb::codegen::find_test_type(graph, "packed", "Status")};
    auto const& scalars{graph.definitions().integer_scalars};
    auto const scalar{graph.definition(health)};
    auto const row{scalars.index(scalar)};
    EXPECT_EQ(scalars.bit_width[row], 12U);
    EXPECT_EQ(scalars.minimum_value[row], lispb::codegen::PackedIntegerValue{0});
    EXPECT_EQ(scalars.maximum_value[row], lispb::codegen::PackedIntegerValue{1000});
    EXPECT_EQ(scalars.named_codes[row].size(), 1U);
    EXPECT_FALSE(is_valid(scalars.cpp_representation[row]));
    auto const& layout{graph.bit_layout(status)};
    ASSERT_EQ(layout.placements.size(), 1U);
    EXPECT_EQ(layout.placements[0].type, health);
    EXPECT_EQ(layout.placements[0].bits, 12U);
    EXPECT_EQ(layout.storage_bits, 16U);
    codegen::expect_dependency_edge(graph, status, health);
}

TEST(SemanticTypeGraph, RetainsPackedPhysicalOrdering) {
    lispb::codegen::CompilerTestContext ctx;
    auto const manifest{lispb::codegen::parse_test_manifest(ctx, R"(
      (module wire :header "Wire.h"
        (record Header :layout packed :bits 32 :byte-order big :bit-order msb-first
          (member kind std::uint8_t)
          (projections (cpp)))))")};
    auto const graph{resolve_type_graph(manifest)};
    auto const header{*lispb::codegen::find_test_type(graph, "wire", "Header")};
    auto const& records{graph.definitions().records};
    auto const row{records.index(graph.definition(header))};
    EXPECT_EQ(records.bit_order[row], lispb::codegen::PackedBitOrder::most_significant_first);
    ASSERT_EQ(graph.bit_layout(header).placements.size(), 1U);
    EXPECT_EQ(graph.bit_layout(header).placements[0].offset, 24U);
}

class InvalidNestedSoaType : public testing::TestWithParam<char const*> {};

TEST_P(InvalidNestedSoaType, RejectsNestedMembersWithoutDeclaredSoaTypes) {
    lispb::codegen::CompilerTestContext ctx;
    auto const manifest{lispb::codegen::parse_test_manifest(
        ctx,
        std::string{"(module test :header \"Test.h\" "
                    "(record Record (member value float)) "
                    "(struct Child (member values array float)) "
                    "(struct Parent (member child nested \""} +
            GetParam() + "\")))")};
    EXPECT_THROW(static_cast<void>(resolve_type_graph(manifest)), std::invalid_argument);
}

INSTANTIATE_TEST_SUITE_P(SemanticTypeGraph,
                         InvalidNestedSoaType,
                         testing::Values("Missing", "int", "Record", "Child*", "Child const"));

TEST(SemanticTypeGraph, ResolvesNestedSoaThroughRegisteredCrossModuleType) {
    lispb::codegen::CompilerTestContext ctx;
    auto const child_type{ctx.storage.cpp_types.intern("first::Child")};
    auto const manifest{lispb::codegen::parse_test_manifest(ctx,
                                                            R"(
        (module first :header "First.h" :namespace first
          (struct Child (member values array float)))
        (module second :header "Second.h" :namespace second
          (struct Child (member values array int))
          (struct Parent
            (member child nested @first_child)
            (function first float :const true
              :body #cpp{return $column(child.values)[0];}cpp#))))",
                                                            {{"first_child", child_type}})};
    auto const graph{resolve_type_graph(manifest)};
    auto const child{lispb::codegen::find_test_type(graph, "first", "Child").value()};
    auto const parent{lispb::codegen::find_test_type(graph, "second", "Parent").value()};
    auto const columns{graph.definitions().soas.columns_of(graph.definition(parent))};
    ASSERT_EQ(columns.size(), 1);
    auto const& members{graph.definitions().soa_columns};
    auto const row{members.index(columns.front())};
    EXPECT_EQ(members.kind[row], lispb::codegen::SoaMemberKind::nested);
    auto const& occurrences{graph.occurrences()};
    EXPECT_EQ(occurrences.type[occurrences.index(members.semantic_type[row])], child);
}

TEST(SemanticTypeGraph, ResolvesSoaColumnRelationshipsAndDependencies) {
    lispb::codegen::CompilerTestContext ctx;
    auto const manifest{codegen::parse_test_manifest(ctx, R"(
        (module tables :header "Tables.h"
          (struct Target (member values array float))
          (struct User
            (member identifiers array std::uint32_t (relation index_into Target))))
    )")};

    auto const graph{resolve_type_graph(manifest)};
    auto const& soas{graph.definitions().soas};
    auto const& soa_columns{graph.definitions().soa_columns};
    auto const& occurrences{graph.occurrences()};
    auto const target{lispb::codegen::find_test_type(graph, "tables", "Target")};
    auto const user{lispb::codegen::find_test_type(graph, "tables", "User")};
    ASSERT_TRUE(target.has_value());
    ASSERT_TRUE(user.has_value());
    auto const& soa{graph.definition(*user)};
    ASSERT_EQ(soas.columns_of(soa).size(), 1U);
    auto const related{soa_columns.relationship[soas.columns_of(soa).front()]};
    ASSERT_TRUE(lispb::schema::is_valid(related));
    EXPECT_EQ(occurrences.type[related], *target);
    codegen::expect_dependency_edge(graph, *user, *target);
}

TEST(SemanticTypeGraph, ResolvesRecordMembersFixedArraysAndDependencies) {
    lispb::codegen::CompilerTestContext ctx;
    auto const manifest{codegen::parse_test_manifest(ctx, R"(
        (module records :header "Records.h"
          (record Position (member x float) (projections (cpp)))
          (record Table (member value float) (projections (cpp)))
          (record Path
            (member points Position :count 8 (relation member_of Table))
            (projections (cpp))))
    )")};

    auto const graph{resolve_type_graph(manifest)};
    auto const& records{graph.definitions().records};
    auto const& record_members{graph.definitions().children};
    auto const& occurrences{graph.occurrences()};
    auto const position{lispb::codegen::find_test_type(graph, "records", "Position")};
    auto const table{lispb::codegen::find_test_type(graph, "records", "Table")};
    auto const path{lispb::codegen::find_test_type(graph, "records", "Path")};
    ASSERT_TRUE(position.has_value());
    ASSERT_TRUE(table.has_value());
    ASSERT_TRUE(path.has_value());
    auto const& record{graph.definition(*path)};
    ASSERT_EQ(records.members_of(record).size(), 1U);
    EXPECT_EQ(
        occurrences.type[occurrences.index(
            record_members.semantic_type[record_members.index(records.members_of(record)[0])])],
        *position);
    EXPECT_EQ(record_members.count[record_members.index(records.members_of(record)[0])], 8);
    auto const related{record_members.relationship[records.members_of(record).front()]};
    ASSERT_TRUE(lispb::schema::is_valid(related));
    EXPECT_EQ(occurrences.type[related], *table);
    codegen::expect_dependency_edge(graph, *path, *position);
    codegen::expect_dependency_edge(graph, *path, *table);
}

TEST(SemanticTypeGraph, RejectsDirectAndIndirectByValueRecordCycles) {
    for (auto const source : {
             R"((module records :header "Records.h"
              (record Record (member self Record) (projections (cpp)))))",
             R"((module records :header "Records.h"
              (record First (member second Second) (projections (cpp)))
              (record Second (member first First) (projections (cpp)))))",
         }) {
        SCOPED_TRACE(source);
        codegen::CompilerTestContext ctx;
        auto const manifest{codegen::parse_test_manifest(ctx, source)};
        EXPECT_THROW(static_cast<void>(resolve_type_graph(manifest)), std::invalid_argument);
    }
}

TEST(SemanticTypeGraph, PointerSelfReferenceIsNotByValueRecursion) {
    lispb::codegen::CompilerTestContext ctx;
    auto const manifest{codegen::parse_test_manifest(ctx, R"(
        (module records :header "Records.h"
          (record Node
            (member next (type-ref Node :suffix "*"))
            (projections (cpp))))
    )")};

    EXPECT_NO_THROW(static_cast<void>(resolve_type_graph(manifest)));
}

TEST(SemanticTypeGraph, ClassifiesBoundedUsesWithoutDiscardingSpelling) {
    lispb::codegen::CompilerTestContext ctx;
    auto& storage{ctx.storage};
    auto const registry{codegen::make_test_registry(ctx)};
    auto resolve =
        [&](std::string_view name, std::string_view suffix, std::string_view nested = {}) {
            auto& refs{storage.declarations.type_refs};
            auto const ref{codegen::make_test_type_ref(ctx, name)};
            refs.suffix[ref] = storage.strings.intern(suffix);
            if (!nested.empty()) {
                refs.nested[ref] = storage.strings.intern(nested);
            }
            return codegen::resolve_type_use(ref, registry);
        };
    auto const pointer{resolve("float", " const* const*")};
    EXPECT_EQ(storage.cpp_types.spelling(pointer.cpp_type), "float const* const*");
    EXPECT_EQ(pointer.physical.form, lispb::codegen::PhysicalTypeForm::object_pointer);
    EXPECT_EQ(storage.strings.view(pointer.physical.object_spelling), "float");
    EXPECT_TRUE(pointer.physical.flags.names_semantic_type());
    EXPECT_FALSE(pointer.physical.flags.cv_qualified());
    EXPECT_FALSE(pointer.physical.contains_value());
    auto const value{resolve("float", " const")};
    EXPECT_TRUE(value.physical.contains_value());
    EXPECT_TRUE(value.physical.flags.cv_qualified());
    for (auto const suffix : {"&", "&&", "* const&"}) {
        auto const reference{resolve("float", suffix)};
        EXPECT_FALSE(reference.physical.contains_value());
        EXPECT_NE(reference.physical.form, lispb::codegen::PhysicalTypeForm::value);
    }
    for (auto const suffix : {"[4]", "(*)()", " Owner::*", "*[]"}) {
        auto const unsupported{resolve("float", suffix)};
        EXPECT_EQ(unsupported.physical.form, lispb::codegen::PhysicalTypeForm::unsupported)
            << suffix;
        EXPECT_FALSE(
            lispb::codegen::physical_type_diagnostic(storage.cpp_types, unsupported.cpp_type)
                .empty());
    }
    auto const nested{resolve("Owner", "", "Inner")};
    EXPECT_EQ(storage.strings.view(nested.physical.object_spelling), "Owner::Inner");
    EXPECT_FALSE(nested.physical.contains_value());
}

TEST(SemanticTypeGraph, ResolvesRawUnionAlternativesAndDependencies) {
    lispb::codegen::CompilerTestContext ctx;
    auto const manifest{codegen::parse_test_manifest(ctx, R"(
        (module payloads :header "Payloads.h"
          (union Payload
            (member identifier std::uint32_t)
            (member bytes std::uint8_t :count 12)
            (projections (cpp))))
    )")};

    auto const graph{resolve_type_graph(manifest)};
    auto const& unions{graph.definitions().unions};
    auto const& union_alternatives{graph.definitions().children};
    auto const& occurrences{graph.occurrences()};
    auto const payload{lispb::codegen::find_test_type(graph, "payloads", "Payload")};
    ASSERT_TRUE(payload.has_value());
    auto const& union_type{graph.definition(*payload)};
    ASSERT_EQ(unions.alternatives_of(union_type).size(), 2U);
    EXPECT_EQ(text(ctx.storage,
                   union_alternatives
                       .name[union_alternatives.index(unions.alternatives_of(union_type)[0])]),
              "identifier");
    EXPECT_EQ(text(ctx.storage,
                   graph.cpp_spelling(occurrences.type[occurrences.index(
                       union_alternatives.semantic_type[union_alternatives.index(
                           unions.alternatives_of(union_type)[0])])])),
              "std::uint32_t");
    EXPECT_EQ(
        union_alternatives.count[union_alternatives.index(unions.alternatives_of(union_type)[1])],
        12);
    EXPECT_EQ(graph.dependencies_of(*payload).size(), 2U);
}

TEST(SemanticTypeGraph, RejectsUnionAndMixedAggregateCycles) {
    for (auto const source : {
             R"((module payloads :header "Payloads.h" :namespace payloads
              (union Payload (member self Payload))))",
             R"((module records :header "Records.h" :namespace records
              (record Record (member payload payloads::Payload) (projections (cpp))))
            (module payloads :header "Payloads.h" :namespace payloads
              (union Payload (member record records::Record) (projections (cpp)))))",
         }) {
        SCOPED_TRACE(source);
        codegen::CompilerTestContext ctx;
        auto const manifest{codegen::parse_test_manifest(ctx, source)};
        EXPECT_THROW(static_cast<void>(resolve_type_graph(manifest)), std::invalid_argument);
    }
}

TEST(SemanticTypeGraph, ResolvesTaggedUnionDiscriminantMappingsAndDependencies) {
    lispb::codegen::CompilerTestContext ctx;
    auto const manifest{lispb::codegen::parse_test_manifest(ctx, R"(
      (module payloads :header "Payloads.h"
        (enum Kind :bit-width 2 (value Point) (value Samples))
        (integer-scalar Coordinate :bit-width 8)
        (record Point (member x @Coordinate) (member y @Coordinate))
        (record Samples (member values @Coordinate :count 4))
        (union Payload (case Point @Point) (case Samples @Samples))
        (record Event :layout packed :bits 64
          (member tag @Kind)
          (member payload @Payload :bits 62 :tag tag)
          (projections (cpp)))))")};
    auto const graph{resolve_type_graph(manifest)};
    auto const event{*lispb::codegen::find_test_type(graph, "payloads", "Event")};
    auto const payload{*lispb::codegen::find_test_type(graph, "payloads", "Payload")};
    auto const kind{*lispb::codegen::find_test_type(graph, "payloads", "Kind")};
    auto const& children{graph.definitions().children};
    auto const members{graph.definitions().records.members_of(graph.definition(event))};
    ASSERT_EQ(members.size(), 2U);
    EXPECT_EQ(text(ctx.storage, children.tag[children.index(members[1])]), "tag");
    auto const alternatives{graph.definitions().unions.alternatives_of(graph.definition(payload))};
    ASSERT_EQ(alternatives.size(), 2U);
    EXPECT_EQ(text(ctx.storage, children.case_label[children.index(alternatives[0])]), "Point");
    auto const& layout{graph.bit_layout(event)};
    EXPECT_EQ(layout.encoded_bits, 64U);
    auto const leaf{std::ranges::find(layout.placements, "payload_point_x", &BitPlacement::path)};
    ASSERT_NE(leaf, layout.placements.end());
    EXPECT_EQ(leaf->offset, 2U);
    EXPECT_EQ(leaf->bits, 8U);
    ASSERT_EQ(leaf->guards.size(), 1U);
    EXPECT_EQ(leaf->guards[0].enumeration, kind);
    EXPECT_EQ(leaf->guards[0].offset, 0U);
    EXPECT_EQ(leaf->guards[0].value, 0U);
    EXPECT_NE(std::ranges::find(graph.dependencies_of(event), payload),
              graph.dependencies_of(event).end());
    EXPECT_NE(std::ranges::find(graph.dependencies_of(event), kind),
              graph.dependencies_of(event).end());
}

TEST(SemanticTypeGraph, RejectsPackedFixedPointHelperNameCollisions) {
    for (auto const name : {"distance_value",
                            "set_distance_value",
                            "try_encode_distance_value",
                            "distance_fractional_bits",
                            "distance_raw_layout"}) {
        SCOPED_TRACE(name);
        lispb::codegen::CompilerTestContext ctx;
        auto const source{std::string{R"(
          (module values :header "Values.h"
            (fixed-point Distance :total-bits 16 :form (binary-point :signed true :fractional-bits 4) :rounding toward-zero)
            (record Position :layout packed
              (member distance @Distance)
              (member )"} +
                          name + R"( std::uint8_t)
              (projections (cpp)))))"};
        auto const manifest{lispb::codegen::parse_test_manifest(ctx, source)};
        EXPECT_THROW(resolve_type_graph(manifest), std::invalid_argument);
    }
}

TEST(SemanticTypeGraph, RejectsPackedAccessorMatchingOwningTypeName) {
    for (auto const kind : {"record", "union"}) {
        SCOPED_TRACE(kind);
        lispb::codegen::CompilerTestContext ctx;
        auto const source{std::string{"(module values :header \"Values.h\" ("} + kind +
                          " value :layout packed (member value std::uint8_t) "
                          "(projections (cpp))))"};
        auto const manifest{lispb::codegen::parse_test_manifest(ctx, source)};
        EXPECT_THROW(resolve_type_graph(manifest), std::invalid_argument);
    }
}

TEST(SemanticTypeGraph, RejectsPackedRootMetadataNameCollisions) {
    for (auto const name : {"extract", "insert", "storage", "storage_type", "packed_integer_tag"}) {
        SCOPED_TRACE(name);
        lispb::codegen::CompilerTestContext ctx;
        auto const source{std::string{R"((module values :header "Values.h"
          (record Value :layout packed (member )"} +
                          name + " std::uint8_t) (projections (cpp))))"};
        auto const manifest{lispb::codegen::parse_test_manifest(ctx, source)};
        EXPECT_THROW(resolve_type_graph(manifest), std::invalid_argument);
    }
    for (auto const kind : {"record", "union"}) {
        for (auto const name : {"Base",
                                "extract",
                                "insert",
                                "storage",
                                "storage_type",
                                "packed_integer_tag",
                                "raw_value",
                                "from_raw",
                                "is_valid",
                                "value_"}) {
            SCOPED_TRACE(kind);
            SCOPED_TRACE(name);
            lispb::codegen::CompilerTestContext ctx;
            auto const source{std::string{"(module values :header \"Values.h\" ("} + kind + ' ' +
                              name +
                              " :layout packed (member data std::uint8_t) (projections (cpp))))"};
            auto const manifest{lispb::codegen::parse_test_manifest(ctx, source)};
            EXPECT_THROW(resolve_type_graph(manifest), std::invalid_argument);
        }
        lispb::codegen::CompilerTestContext ctx;
        auto const source{
            std::string{"(module values :header \"Values.h\" ("} + kind +
            " RawTag :layout packed (member Base std::uint8_t) (projections (cpp))))"};
        auto const manifest{lispb::codegen::parse_test_manifest(ctx, source)};
        EXPECT_NO_THROW(resolve_type_graph(manifest));
    }
}

TEST(SemanticTypeGraph, RejectsScalarNamedCodesCollidingWithDomainMetadata) {
    for (auto const name :
         {"Base", "extract", "insert", "storage", "packed_integer_tag", "value_layout"}) {
        SCOPED_TRACE(name);
        lispb::codegen::CompilerTestContext ctx;
        auto const source{std::string{R"((module values :header "Values.h"
          (integer-scalar Value :bit-width 8 (code )"} +
                          name + " :value 1) (projections (cpp))))"};
        auto const manifest{lispb::codegen::parse_test_manifest(ctx, source)};
        EXPECT_THROW(resolve_type_graph(manifest), std::invalid_argument);
    }
    for (auto const name : {"Base",
                            "extract",
                            "insert",
                            "storage",
                            "storage_type",
                            "packed_integer_tag",
                            "value_type",
                            "value_layout",
                            "value",
                            "set_value",
                            "is_valid_value",
                            "raw_value",
                            "from_raw",
                            "is_valid",
                            "value_"}) {
        SCOPED_TRACE(name);
        lispb::codegen::CompilerTestContext ctx;
        auto const source{std::string{"(module values :header \"Values.h\" (integer-scalar "} +
                          name + " :bit-width 8 (projections (cpp))))"};
        auto const manifest{lispb::codegen::parse_test_manifest(ctx, source)};
        EXPECT_THROW(resolve_type_graph(manifest), std::invalid_argument);
    }
}

TEST(SemanticTypeGraph, RejectsPackedValidationAndEncodingMetadataCollisions) {
    for (auto const source : {
             R"((module values :header "Values.h"
               (integer-scalar Health :bit-width 8 :minimum 0 :maximum 100)
               (record Value :layout packed (member health @Health)
                 (member is_valid_health std::uint8_t) (projections (cpp)))))",
             R"((module values :header "Values.h"
               (enum Mode :bit-width 8 (value first) (projections (cpp)))
               (record Value :layout packed (member mode @Mode)
                 (member mode_layout std::uint8_t) (projections (cpp)))))",
             R"((module values :header "Values.h"
               (integer-scalar Health :bit-width 8 :minimum 0 :maximum 100)
               (optional-presence-bit MaybeHealth :source @Health)
               (record Value :layout packed (member maybe @MaybeHealth)
                 (member maybe_encoded_payload_layout std::uint8_t) (projections (cpp)))))",
             R"((module values :header "Values.h"
               (record invalid_value :layout packed :invalid-value 255
                 (member data std::uint8_t) (projections (cpp)))))",
             R"((module values :header "Values.h"
               (fixed-point value_layout :total-bits 8 :form (range :minimum 0 :maximum 100)
                 (projections (cpp)))))",
             R"((module values :header "Values.h"
               (fixed-point packed_integer_tag :total-bits 8 :form (range :minimum 0 :maximum 100)
                 (projections (cpp)))))",
             R"((module values :header "Values.h"
               (fixed-point decoded_value :total-bits 8 :form (range :minimum 0 :maximum 1)
                 (projections (cpp)))))",
             R"((module values :header "Values.h"
               (fixed-point value_minimum :total-bits 8 :form (range :minimum 0 :maximum 1)
                 (projections (cpp)))))",
             R"((module values :header "Values.h"
               (integer-scalar Source :bit-width 8)
               (linear-quantized value_layout :source @Source :bits 6 :reserved-codes 1
                 :clipping clamp (projections (cpp)))))",
             R"((module values :header "Values.h"
               (integer-scalar Source :bit-width 8)
               (optional-presence-bit payload_layout :source @Source (projections (cpp)))))",
             R"((module values :header "Values.h"
               (integer-scalar Source :bit-width 8)
               (optional-presence-bit value_layout :source @Source (projections (cpp)))))",
             R"((module values :header "Values.h"
               (integer-scalar Source :bit-width 8 :minimum 0 :maximum 100 (code Absent :value 255 :sentinel true))
               (optional-sentinel sentinel :source @Source :sentinel Absent (projections (cpp)))))",
             R"((module values :header "Values.h"
               (integer-scalar Source :bit-width 8 :minimum 0 :maximum 100 (code Invalid :value 255 :sentinel true))
               (optional-sentinel payload_Invalid :source @Source :sentinel Invalid (projections (cpp)))))"}) {
        SCOPED_TRACE(source);
        lispb::codegen::CompilerTestContext ctx;
        auto const manifest{lispb::codegen::parse_test_manifest(ctx, source)};
        EXPECT_THROW(resolve_type_graph(manifest), std::invalid_argument);
    }
    for (auto const source : {
             R"((module values :header "Values.h"
               (integer-scalar Source :bit-width 8)
               (optional-presence-bit presence_mask :source @Source (projections (cpp)))
               (fixed-point Distance :total-bits 16 :form (binary-point :signed true :fractional-bits 4))
               (record Position :layout packed
                 (member distance @Distance)
                 (member distance_magnitude_bits std::uint8_t)
                 (member maybe @presence_mask)
                 (member maybe_encoded_presence_mask std::uint8_t)
                 (projections (cpp)))))",
             R"((module values :header "Values.h"
               (record value_type :layout packed (member data std::uint8_t) (projections (cpp)))
               (record invalid_value :layout packed (member data std::uint8_t) (projections (cpp)))
               (integer-scalar value_field :bit-width 8 (projections (cpp)))
               (integer-scalar RawTag :bit-width 8 (projections (cpp)))))",
             R"((module values :header "Values.h"
               (integer-scalar Source :bit-width 8)
               (optional-presence-bit payload_type :source @Source (projections (cpp)))
               (optional-presence-bit payload_field :source @Source (projections (cpp)))
               (record Value :layout packed
                 (member maybe @payload_type)
                 (member maybe_encoded_payload_type std::uint8_t)
                 (member maybe_encoded_payload_field std::uint8_t)
                 (projections (cpp)))))",
             R"((module values :header "Values.h"
               (fixed-point minimum_value :total-bits 8 :form (range :minimum 0 :maximum 100) (projections (cpp)))
               (fixed-point maximum_value :total-bits 8 :form (range :minimum 0 :maximum 100) (projections (cpp)))))",
             R"((module values :header "Values.h"
               (enum Mode :bit-width 8 (value first) (projections (cpp)))
               (record Value :layout packed (member mode @Mode)
                 (member mode_first_code std::uint8_t)
                 (member mode_range std::uint8_t)
                 (member mode_range_type std::uint8_t)
                 (member mode_type std::uint8_t)
                 (member mode_field std::uint8_t)
                 (projections (cpp)))))",
             R"((module values :header "Values.h"
               (integer-scalar Value :bit-width 8
                 (code minimum_value :value 1) (code maximum_value :value 2)
                 (projections (cpp)))
               (record Metadata :layout packed
                 (member encoded_bits std::uint8_t)
                 (member storage_bits std::uint8_t)
                 (member default_raw_value std::uint8_t)
                 (projections (cpp)))))"}) {
        SCOPED_TRACE(source);
        lispb::codegen::CompilerTestContext ctx;
        auto const manifest{lispb::codegen::parse_test_manifest(ctx, source)};
        EXPECT_NO_THROW(resolve_type_graph(manifest));
    }
}

TEST(SemanticTypeGraph, RejectsInvalidPackedDefaultsAcrossEncodings) {
    for (auto const body : {"(member value std::uint8_t :default -1)",
                            "(member value std::int8_t :default 255)",
                            "(member value @Signed :default 255)",
                            "(member value @Unsigned :default -1)",
                            "(member value @Present :default 456)",
                            "(member value @Sentinel :default 200)",
                            "(member value @SignedPresent :default 384)",
                            "(member value @SignedSentinel :default 128)",
                            "(member value @Child :default 1)",
                            "(member value @Choices :default 1)",
                            ("(member kind @Kind) (member payload @Choices :tag kind) "
                             "(member value @Health :default 999)")}) {
        SCOPED_TRACE(body);
        lispb::codegen::CompilerTestContext ctx;
        auto const source{std::string{R"((module values :header "Values.h"
          (integer-scalar Health :bit-width 8 :minimum 0 :maximum 100
            (code Absent :value 255 :sentinel true))
          (fixed-point Signed :total-bits 8 :form (binary-point :signed true :fractional-bits 0))
          (fixed-point Unsigned :total-bits 8 :form (binary-point :signed false :fractional-bits 0))
          (optional-presence-bit Present :source @Health)
          (optional-sentinel Sentinel :source @Health :sentinel Absent)
          (integer-scalar SignedHealth :signed true :bit-width 8 :minimum -100 :maximum 100
            (code Absent :value -127 :sentinel true))
          (optional-presence-bit SignedPresent :source @SignedHealth)
          (optional-sentinel SignedSentinel :source @SignedHealth :sentinel Absent)
          (record Child (member value @Health))
          (enum Kind :bit-width 1 (value Child))
          (union Choices (member child @Child :case Child))
          (record Value :layout packed )"} +
                          body + " (projections (cpp))))"};
        auto const manifest{lispb::codegen::parse_test_manifest(ctx, source)};
        EXPECT_THROW(resolve_type_graph(manifest), std::invalid_argument);
    }
}

TEST(SemanticTypeGraph, AcceptsValidPackedOptionalAndSignedDefaults) {
    lispb::codegen::CompilerTestContext ctx;
    auto const manifest{lispb::codegen::parse_test_manifest(ctx, R"(
      (module values :header "Values.h"
        (integer-scalar Health :bit-width 8 :minimum 0 :maximum 100
          (code Absent :value 255 :sentinel true))
        (integer-scalar SignedHealth :signed true :bit-width 8 :minimum -100 :maximum 100
          (code Absent :value -128 :sentinel true))
        (fixed-point Signed :total-bits 8 :form (binary-point :signed true :fractional-bits 0))
        (optional-presence-bit Present :source @Health)
        (optional-sentinel Sentinel :source @Health :sentinel Absent)
        (optional-presence-bit SignedPresent :source @SignedHealth)
        (optional-sentinel SignedSentinel :source @SignedHealth :sentinel Absent)
        (record Value :layout packed
          (member signed_value @Signed :default -1)
          (member absent @Present :default 200)
          (member present @Present :default 356)
          (member sentinel @Sentinel :default 255)
          (member signed_present @SignedPresent :default 511)
          (member signed_sentinel @SignedSentinel :default 128)
          (projections (cpp)))))")};
    auto const graph{resolve_type_graph(manifest)};
    auto const type{*lispb::codegen::find_test_type(graph, "values", "Value")};
    EXPECT_TRUE(graph.bit_layout(type).default_raw_value.has_value());
}

TEST(SemanticTypeGraph, RejectsSignedEnumProjectionInPackedRecord) {
    lispb::codegen::CompilerTestContext ctx;
    auto const manifest{lispb::codegen::parse_test_manifest(ctx, R"(
      (module values :header "Values.h"
        (enum Kind :bit-width 8 (value First) (value Second)
          (projections (cpp :storage std::int16_t)))
        (record Value :layout packed (member kind @Kind) (projections (cpp)))))")};
    EXPECT_THROW(resolve_type_graph(manifest), std::invalid_argument);
}

TEST(SemanticTypeGraph, PackedEnumProjectionOverridesAuthoredUnderlyingStorage) {
    lispb::codegen::CompilerTestContext ctx;
    auto const manifest{lispb::codegen::parse_test_manifest(ctx, R"(
      (module values :header "Values.h"
        (enum Kind std::int16_t :bit-width 8 (value First) (value Second)
          (projections (cpp :storage std::uint16_t)))
        (record Value :layout packed (member kind @Kind) (projections (cpp)))))")};
    EXPECT_NO_THROW(resolve_type_graph(manifest));
}

TEST(SemanticTypeGraph, TaggedPackedDefaultsRemainDisabledAfterValidation) {
    lispb::codegen::CompilerTestContext ctx;
    auto const manifest{lispb::codegen::parse_test_manifest(ctx, R"(
      (module values :header "Values.h"
        (integer-scalar Health :bit-width 8 :minimum 0 :maximum 100)
        (enum Kind :bit-width 1 (value Health))
        (union Choices (member health @Health :default 42))
        (record Value :layout packed
          (member kind @Kind :default 0)
          (member payload @Choices :tag kind)
          (member other @Health :default 100)
          (projections (cpp)))))")};
    auto const graph{resolve_type_graph(manifest)};
    auto const type{*lispb::codegen::find_test_type(graph, "values", "Value")};
    EXPECT_FALSE(graph.bit_layout(type).default_raw_value.has_value());
}

TEST(SemanticTypeGraph, UnionDefaultsSelectOneCompleteAlternative) {
    lispb::codegen::CompilerTestContext ctx;
    auto const manifest{lispb::codegen::parse_test_manifest(ctx, R"(
      (module values :header "Values.h"
        (integer-scalar Code :bit-width 2 :minimum 1 :maximum 2)
        (union Choice :layout packed
          (member first @Code :default 1)
          (member second @Code :default 2)
          (projections (cpp)))
        (union Partial :layout packed
          (member first @Code)
          (member second @Code :default 2)
          (projections (cpp)))
        (record Nested :layout packed
          (member choice @Choice)
          (member suffix @Code :default 2)
          (projections (cpp)))))")};
    auto const graph{resolve_type_graph(manifest)};
    auto const choice{*lispb::codegen::find_test_type(graph, "values", "Choice")};
    auto const partial{*lispb::codegen::find_test_type(graph, "values", "Partial")};
    auto const nested{*lispb::codegen::find_test_type(graph, "values", "Nested")};
    EXPECT_EQ(graph.bit_layout(choice).default_raw_value, 1U);
    EXPECT_EQ(graph.bit_layout(partial).default_raw_value, 2U);
    EXPECT_EQ(graph.bit_layout(nested).default_raw_value, 9U);
}

TEST(SemanticTypeGraph, KeepsUnknownRegisteredTypesAsExternalLeaves) {
    lispb::codegen::CompilerTestContext ctx;
    auto& storage{ctx.storage};
    auto const manifest{codegen::parse_test_manifest(
        ctx,
        R"(
        (module mode :header "Mode.h"
          (enum Mode uint8 (value Value) (projections (cpp)))))",
        {{"native_handle", storage.cpp_types.intern("NativeHandle")}})};
    auto const graph{resolve_type_graph(manifest)};
    auto const handle{graph.find_registered(storage.strings.find("native_handle"))};
    ASSERT_TRUE(handle.has_value());
    EXPECT_EQ(graph.definition(*handle).kind(), lispb::schema::TypeDefinitionKind::external);
    EXPECT_EQ(graph.strings().view(graph.cpp_spelling(*handle)), "NativeHandle");
    EXPECT_TRUE(graph.dependencies_of(*handle).empty());
}

TEST(SemanticTypeGraph, RejectsAmbiguousRegisteredDeclarationBindings) {
    codegen::CompilerTestContext ctx;
    auto const manifest{
        codegen::parse_test_manifest(ctx,
                                     R"(
        (module first :header "First.h" :namespace project
          (enum Mode uint8 (value Value) (projections (cpp))))
        (module second :header "Second.h" :namespace project
          (enum Mode uint8 (value Value) (projections (cpp)))))",
                                     {{"mode", ctx.storage.cpp_types.intern("project::Mode")}})};
    EXPECT_THROW(static_cast<void>(resolve_type_graph(manifest)), std::invalid_argument);
}

TEST(SemanticTypeGraph, RejectsInvalidAndDuplicateDeclaredIdentities) {
    for (auto const name : {"", "Mode"}) {
        codegen::CompilerTestContext ctx;
        auto const manifest{codegen::parse_test_manifest(ctx, R"(
            (module types :header "Types.h"
              (enum Mode uint8 (value Value))
              (enum Other uint8 (value Value))))")};
        auto& store{manifest.declarations};
        auto const second{
            store.items(store.normal_modules.declarations[manifest.modules.front()]).back()};
        store.enums.name[second] = ctx.storage.strings.intern(name);
        EXPECT_THROW(static_cast<void>(resolve_type_graph(manifest)), std::invalid_argument);
    }
}

TEST(SemanticTypeGraph, RejectsUnresolvedRegisteredReferences) {
    codegen::CompilerTestContext ctx;
    auto const manifest{codegen::parse_test_manifest(ctx, R"(
        (module mode :header "Mode.h"
          (enum Mode @missing (value Value) (projections (cpp)))))")};
    EXPECT_THROW(static_cast<void>(resolve_type_graph(manifest)), std::invalid_argument);
}

TEST(SemanticTypeGraph, ReferenceLookupMatchesResolverBindings) {
    codegen::CompilerTestContext ctx;
    auto& storage{ctx.storage};
    auto const manifest{
        codegen::parse_test_manifest(ctx,
                                     R"(
        (module A :header "A.h" :namespace game
          (record Foo (member value int32) (projections (cpp)))
          (record Bar (member value int32) (projections (cpp)))
          (record User
            (member local Foo)
            (member qualified game::Bar)
            (member registered @bar)
            (member suffixed (type-ref Foo :suffix "*"))
            (member ambiguous game::Foo)
            (projections (cpp))))
        (module B :header "B.h" :namespace game
          (record Foo (member value int32) (projections (cpp)))))",
                                     {{"bar", storage.cpp_types.intern("game::Bar")}})};
    auto const graph{resolve_type_graph(manifest)};
    auto const& semantic_record_members{graph.definitions().children};
    auto const& semantic_records{graph.definitions().records};
    auto const& occurrences{graph.occurrences()};
    auto const& store{storage.declarations};
    auto const module{manifest.modules.front()};
    auto const schema{
        store.items(store.normal_modules.declarations[store.normal_modules.index(module)]).back()};
    auto const& user{graph.definition(*lispb::codegen::find_test_type(graph, "A", "User"))};
    auto const bound_member_count{store.records.members[store.records.index(schema)].size() - 1};
    for (std::size_t index{}; index < bound_member_count; ++index) {
        EXPECT_EQ(graph.find_reference(
                      store.child_occurrences.type[store.child_occurrences.index(
                          store.items(store.records.members[store.records.index(schema)])[index])],
                      module),
                  occurrences.type[occurrences.index(
                      semantic_record_members.semantic_type[semantic_record_members.index(
                          semantic_records.members_of(user)[index])])]);
    }
    EXPECT_FALSE(graph.find_reference(lispb::codegen::make_test_type_ref(ctx, "game::Foo"), module)
                     .has_value());
    EXPECT_EQ(graph.origin(occurrences.type[occurrences.index(
                  semantic_record_members.semantic_type[semantic_record_members.index(
                      semantic_records.members_of(user).back())])]),
              TypeOrigin::cpp_spelling);
    EXPECT_FALSE(graph
                     .find_reference(lispb::codegen::make_test_type_ref(ctx, "Foo"),
                                     lispb::codegen::ModuleHandle{})
                     .has_value());
    EXPECT_FALSE(graph.find_reference(lispb::codegen::make_test_type_ref(ctx, "@missing"), module)
                     .has_value());
}

TEST(SemanticTypeGraph, TreatsRawCppSpellingsAsExplicitExternalLeaves) {
    lispb::codegen::CompilerTestContext ctx;
    auto const manifest{codegen::parse_test_manifest(ctx, R"(
        (module values :header "Values.h"
          (struct Values (member items array ExternalValue))))")};
    auto const graph{resolve_type_graph(manifest)};
    auto const& soas{graph.definitions().soas};
    auto const& soa_columns{graph.definitions().soa_columns};
    auto const& occurrences{graph.occurrences()};
    auto const values{lispb::codegen::find_test_type(graph, "values", "Values")};
    ASSERT_TRUE(values.has_value());
    auto const& soa{graph.definition(*values)};
    ASSERT_EQ(soas.columns_of(soa).size(), 1U);
    EXPECT_EQ(graph.origin(occurrences.type[occurrences.index(
                  soa_columns.semantic_type[soa_columns.index(soas.columns_of(soa).front())])]),
              TypeOrigin::cpp_spelling);
}

TEST(SemanticTypeGraph, SoaOwnerUsesItsLogicalIdentity) {
    lispb::codegen::CompilerTestContext ctx;
    auto& storage{ctx.storage};
    auto& semantic_strings{storage.strings};
    auto const owner_type{storage.cpp_types.intern("model::LogicalRows")};
    auto const manifest{
        codegen::parse_test_manifest(ctx,
                                     R"(
        (module model :header "Model.h" :namespace model
          (struct LogicalRows :equivalent-type Row (member values array float))
          (struct Layout :layout-only true (member xs array float))
          (record Reference (member owner (type-ref LogicalRows :suffix "*")) (projections (cpp)))))",
                                     {{"logical", owner_type}, {"physical", owner_type}})};
    auto const graph{resolve_type_graph(manifest)};
    auto const& soas{graph.definitions().soas};
    auto const& record_members{graph.definitions().children};
    auto const& records{graph.definitions().records};
    auto const& occurrences{graph.occurrences()};
    auto const id{lispb::codegen::find_test_type(graph, "model", "LogicalRows")};
    ASSERT_TRUE(id);
    EXPECT_EQ(text(storage, graph.name(*id)), "LogicalRows");
    EXPECT_EQ(text(storage, graph.cpp_spelling(*id)), "model::LogicalRows");
    EXPECT_EQ(graph.find_registered(semantic_strings.find("logical")), id);
    EXPECT_EQ(graph.find_registered(semantic_strings.find("physical")), id);
    EXPECT_EQ(graph.find_reference(lispb::codegen::make_test_type_ref(ctx, "LogicalRows"),
                                   manifest.modules.front()),
              id);
    auto const& soa{graph.definition(*id)};
    ASSERT_TRUE(lispb::schema::is_valid(soas.equivalent_type[soas.index(soa)]));
    EXPECT_EQ(text(storage,
                   graph.name(
                       occurrences.type[occurrences.index(soas.equivalent_type[soas.index(soa)])])),
              "Row");
    EXPECT_TRUE(
        text(storage, graph.cpp_spelling(*lispb::codegen::find_test_type(graph, "model", "Layout")))
            .empty());
    auto const& reference{
        graph.definition(*lispb::codegen::find_test_type(graph, "model", "Reference"))};
    EXPECT_EQ(occurrences.type[occurrences.index(record_members.semantic_type[record_members.index(
                  records.members_of(reference).front())])],
              *id);
    EXPECT_EQ(
        storage.cpp_types.spelling(occurrences.cpp_type[occurrences.index(
            record_members
                .semantic_type[record_members.index(records.members_of(reference).front())])]),
        "model::LogicalRows*");
}

} // namespace
} // namespace lispb::schema
