#include <lispb/schema/type_graph.h>

#include "schema_analysis.h"
#include "schema_columns.h"

#include <lispb/diagnostics.h>
#include <lispb/error_or.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/schema/declarations/child_occurrences.h>
#include <lispb/schema/declarations/declaration_schema.h>
#include <lispb/schema/declarations/enum_schemas.h>
#include <lispb/schema/declarations/enumerator_schemas.h>
#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/declarations/integer_scalar_schemas.h>
#include <lispb/schema/declarations/module_handle.h>
#include <lispb/schema/declarations/record_schemas.h>
#include <lispb/schema/declarations/schema_range.h>
#include <lispb/schema/declarations/semantic_relation_schemas.h>
#include <lispb/schema/declarations/setting_schemas.h>
#include <lispb/schema/declarations/settings_module_schemas.h>
#include <lispb/schema/declarations/soa_member_schemas.h>
#include <lispb/schema/declarations/soa_schemas.h>
#include <lispb/schema/declarations/tagged_union_schemas.h>
#include <lispb/schema/declarations/type_refs.h>
#include <lispb/schema/enum_domains.h>
#include <lispb/schema/enum_signedness.h>
#include <lispb/schema/indices.h>
#include <lispb/schema/record_fields.h>
#include <lispb/schema/soa_types.h>
#include <lispb/strings.h>
#include <lispb/syntax/indices.h>

#include <algorithm>
#include <cassert>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <format>
#include <iterator>
#include <map>
#include <optional>
#include <ranges>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace lispb {

auto SchemaAnalyzer::finalize() -> DiagnosticId {
    using Result = DiagnosticId;
    graph.settings_.resize(graph.settings.name.size());
    for (auto type : graph.types()) {
        if (type.kind() == LanguageKeyword::enum_) {
            RETURN_IF_ERROR(graph.enum_domains_.append(diagnostics, graph, type));
        }
    }

    RETURN_IF_ERROR(check_cycles(Edges::tables));
    for (auto type : graph.types()) {
        RETURN_IF_ERROR(resolve_definition(type));
    }

    RETURN_IF_ERROR(resolve_settings());
    RETURN_IF_ERROR(check_cycles(Edges::aggregate));
    ASSIGN_OR_RETURN(graph.bit_layouts_, resolve_bit_layouts(diagnostics, graph, aggregate_order));
    return bind_exports();
}

auto SchemaAnalyzer::str(StringId id) const -> std::string {
    return std::string{diagnostics.strings().view(id)};
}
auto SchemaAnalyzer::declaration_name(TypeId id) const -> std::string {
    return str(graph.name(id));
}

auto SchemaAnalyzer::validate_enum_array(TypeId array) -> DiagnosticId {

    auto const& arrays{graph.enum_arrays};
    auto const name{str(graph.name(array))};

    auto const context{std::format("Enum-array '{}'", name)};

    auto const index{arrays.index_type[array]};
    auto const source{graph.type(index)};
    if (source.kind() != LanguageKeyword::enum_ || !graph.enums.enum_array[source] ||
        !graph.type_refs.plain(index)) {
        return diagnostics.add<DiagnosticKind::index_must_be_an_enum_with_enum_array_true>({},
                                                                                           context);
    }

    auto const value{arrays.value_type[array]};
    if (graph.type(value).kind() == LanguageKeyword::enum_array) {
        return diagnostics.add<DiagnosticKind::cannot_contain_another_enum_array>({}, context);
    }

    return {};
}

auto SchemaAnalyzer::validate_tagged_union(TypeId owner) -> DiagnosticId {
    auto const& unions{graph.tagged_unions};
    auto const name{str(graph.name(owner))};

    auto const tag{graph.type(graph.children.type[unions.tag[owner]])};
    auto const& domains{graph.enum_domains()};
    auto const domain{tag};

    auto const cases{unions.cases[owner]};
    auto const& index{domains.indices[domain]};
    if (!index.unique_codes || !index.nonnegative) {
        return diagnostics
            .add<DiagnosticKind::tagged_union_needs_unique_nonnegative_numeric_tag_codes>({}, name);
    }

    auto const values{graph.enums.values[tag]};
    auto const count{values.size()};

    for (std::size_t ordinal{}; ordinal < count; ++ordinal) {
        if (index.live_ordinals[ordinal] != (ordinal < cases.size())) {
            return diagnostics.add<DiagnosticKind::tagged_union_must_have_one_case_per_live_tag>(
                {}, name, str(graph.enumerators.name[values[ordinal]]));
        }
    }

    if (domains.signedness[domain] == EnumSignedness::signed_) {
        return diagnostics.add<DiagnosticKind::tagged_union_requires_an_unsigned_tag>({}, name);
    }

    return {};
}

auto SchemaAnalyzer::validate_integer_scalar(lispb::TypeId const& scalar) -> DiagnosticId {
    auto const& representations{graph.integer_scalars};
    auto const ctx{std::format("Integer scalar '{}'", str(graph.name(scalar)))};

    if (representations.relationship[scalar].has_value()) {

        auto const relation_kind{
            graph.semantic_relations.kind[*representations.relationship[scalar]]};
        if (is_schema_relation_unsigned_index_relation(relation_kind) &&
            graph.integer_scalars.signedness[scalar]) {
            return diagnostics
                .add<DiagnosticKind::relationship_s_requires_an_unsigned_integer_scalar>(
                    {}, ctx, relation_kind);
        }
    }

    return {};
}

auto SchemaAnalyzer::relationship(std::optional<SemanticRelationId> source, std::string_view ctx)
    -> DiagnosticId {
    if (source) {
        auto const target{graph.type(graph.semantic_relations.target[*source])};
        if (target == TypeId::boolean() || target.kind() == LanguageKeyword::external_type) {
            return diagnostics
                .add<DiagnosticKind::relationship_target_must_resolve_to_a_declared_semantic_type>(
                    {}, ctx, declaration_name(target));
        }
    }
    return {};
}

auto SchemaAnalyzer::enum_array_field_names(TypeRefId index) -> ErrorOr<std::vector<StringId>> {
    using Result = ErrorOr<std::vector<StringId>>;

    auto const enumeration{graph.type(index)};
    auto const values{graph.enums.values[enumeration]};
    auto const& enumerators{graph.enumerators};

    std::vector<StringId> names;
    names.reserve(values.size());
    std::set<StringId> seen;

    for (auto const value : values) {
        auto const name{enumerators.serialized_name[value].value_or(enumerators.name[value])};
        auto const key{diagnostics.strings().view(name)};
        if (key.empty() ||
            key.find_first_not_of(
                "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_.?!") !=
                std::string_view::npos) {
            return err<Result>(diagnostics.add<DiagnosticKind::invalid_s7_field_name>({}, key));
        }

        if (!seen.insert(name).second) {
            return err<Result>(diagnostics.add<DiagnosticKind::duplicate_s7_field_name>({}, key));
        }

        names.push_back(name);
    }

    return ok<Result>(std::move(names));
}

auto SchemaAnalyzer::resolve_definition(TypeId type) -> DiagnosticId {
    using Result = DiagnosticId;
    switch (type.kind()) {
        case LanguageKeyword::integer_scalar:
            RETURN_IF_ERROR(validate_integer_scalar(type));
            return relationship(graph.integer_scalars.relationship[type], "Integer scalar");
        case LanguageKeyword::enum_array: {
            RETURN_IF_ERROR(validate_enum_array(type));
            auto& arrays{graph.enum_arrays};
            if (arrays.s7_projection[type]) {
                ASSIGN_OR_RETURN(arrays.field_names[type],
                                 enum_array_field_names(arrays.index_type[type]));
            }
            return {};
        }
        case LanguageKeyword::tagged_union:
            return validate_tagged_union(type);
        case LanguageKeyword::record: {
            auto& records{graph.records};
            ASSIGN_OR_RETURN(records.fields[type], record_fields(diagnostics, graph, type));
            auto const& children{graph.children};
            for (auto child : records.members[type]) {
                auto const ref{children.type[child]};
                if (graph.type(ref) == TypeId::boolean() &&
                    graph.type_refs.form[ref] == LanguageKeyword::value) {
                    auto const kind{children.initializer[child].kind};
                    if (kind != InitializerKind::absent && kind != InitializerKind::boolean &&
                        kind != InitializerKind::type_default && kind != InitializerKind::target) {
                        return diagnostics.add<DiagnosticKind::requires_a_boolean_initializer>(
                            {}, str(children.name[child]));
                    }
                }
                RETURN_IF_ERROR(relationship(children.relationship[child], "Child occurrence"));
            }
            if (records.s7_projection[type]) {
                ASSIGN_OR_RETURN(
                    records.arguments[type],
                    resolve_record_arguments(
                        records.readers[type], diagnostics, graph, records.fields[type], type));
            }
            return {};
        }
        case LanguageKeyword::table:
            for (auto member : graph.soas.members[type]) {
                auto const& columns{graph.soa_columns};
                if (columns.relationship[member]) {
                    RETURN_IF_ERROR(relationship(columns.relationship[member],
                                                 std::format("SOA '{}' member '{}'",
                                                             declaration_name(type),
                                                             str(columns.name[member]))));
                }
            }
            return {};
        default:
            return {};
    }
}

auto SchemaAnalyzer::resolve_settings() -> DiagnosticId {
    auto const& modules{graph.settings_modules};
    auto const& settings{graph.settings};
    auto const& fields{graph.records.fields};
    for (auto module : graph.modules) {
        if (module.kind() != LanguageKeyword::settings_module) {
            continue;
        }

        auto const state{graph.type(modules.storage[module])};
        if (state.kind() != LanguageKeyword::record) {
            return diagnostics.add<
                DiagnosticKind::declare_the_settings_storage_record_before_the_settings_module>(
                modules.span[module]);
        }

        for (auto setting : modules.settings_list[module]) {
            auto const group{fields[state].find(settings.category[setting])};
            if (!group || group->storage.value) {
                return diagnostics
                    .add<DiagnosticKind::setting_category_has_no_matching_state_record_member>(
                        settings.span[setting]);
            }

            auto const category{graph.type(graph.children.type[group->member])};
            if (category.kind() != LanguageKeyword::record) {
                return diagnostics.add<
                    DiagnosticKind::declare_the_settings_storage_record_before_the_settings_module>(
                    settings.span[setting]);
            }

            auto const field{fields[category].find(settings.name[setting])};
            if (!field) {
                return diagnostics.add<DiagnosticKind::setting_has_no_matching_state_record_member>(
                    settings.span[setting]);
            }

            graph.settings_[setting] = *field;
        }
    }

    return {};
}

auto SchemaAnalyzer::check_cycles(Edges edges) -> DiagnosticId {
    using Result = DiagnosticId;

    std::vector<std::uint8_t> states(graph.slot_count());
    std::vector<TypeId> path;
    auto visit = [&](auto&& self, TypeId type) -> DiagnosticId {
        using Result = DiagnosticId;

        auto& state{states[graph.index(type)]};
        if (state == 2) {
            return {};
        }

        if (state == 1) {
            if (edges == Edges::tables) {
                return diagnostics.add<DiagnosticKind::cyclic_nested_soa>({},
                                                                          declaration_name(type));
            }

            std::string message;

            for (auto it{std::ranges::find(path, type)}; it != path.end(); ++it) {
                message += declaration_name(*it) + " -> ";
            }

            message += declaration_name(type);
            return diagnostics.add<DiagnosticKind::illegal_by_value_aggregate_cycle>({}, message);
        }

        state = 1;
        path.push_back(type);
        auto follow = [&](TypeId next) { return self(self, next); };

        if (edges == Edges::tables) {
            RETURN_IF_ERROR(resolve_table(type, follow));
        } else {
            RETURN_IF_ERROR(aggregate_edges(type, follow));
        }

        path.pop_back();
        if (edges == Edges::aggregate) {
            aggregate_order.push_back(type);
        }

        state = 2;
        return {};
    };

    for (auto type : graph.types()) {
        RETURN_IF_ERROR(visit(visit, type));
    }

    return {};
}

auto SchemaAnalyzer::resolve_table(TypeId type, auto follow) -> DiagnosticId {
    using Result = DiagnosticId;

    if (type.kind() != LanguageKeyword::table) {
        return {};
    }

    auto const& members{graph.soa_columns};
    auto const schema{type};

    auto& table{graph.tables_[schema]};
    table.mapped = graph.soas.equivalent_type[schema].has_value();
    std::set<std::string> leaves;
    auto append = [&](TableColumn column) -> DiagnosticId {
        auto const member{column.path.back()};
        auto const& name{column.name};
        if (!is_valid(graph.nested(member)) && !leaves.insert(name).second) {
            return diagnostics.add<DiagnosticKind::single_allocation_flattened_leaf_name_collision>(
                {}, name);
        }

        table.columns.push_back(std::move(column));
        return {};
    };

    for (auto member : graph.soas.members[schema]) {
        auto const name{members.name[member]};
        if (!table.direct.emplace(name, member).second) {
            return diagnostics.add<DiagnosticKind::contains_duplicate_name>(
                {}, std::format("Table '{}' columns", str(graph.name(schema))), str(name));
        }

        if (members.mask_field[member]) {
            table.mask_members.push_back(member);
        }

        table.mapped &= members.equivalent_member[member].has_value();
        auto const child{graph.nested(member)};
        RETURN_IF_ERROR(append({str(name), {member}}));
        if (is_valid(child)) {
            RETURN_IF_ERROR(follow(child));
            auto const& nested{graph.table(child)};
            table.mapped &= nested.mapped;

            for (auto const& leaf : nested.columns) {
                TableColumn column{std::format("{}_{}", str(name), leaf.name), {member}};
                column.path.append_range(leaf.path);
                RETURN_IF_ERROR(append(std::move(column)));
            }
        }
    }

    return {};
}

auto SchemaAnalyzer::aggregate_edges(TypeId type, auto visit) const -> DiagnosticId {
    using Result = DiagnosticId;

    auto follow = [&](TypeRefId const reference) -> DiagnosticId {
        using Result = DiagnosticId;

        if (is_valid(reference) && graph.type_refs.form[reference] == LanguageKeyword::value) {
            RETURN_IF_ERROR(visit(graph.type(reference)));
        }

        return {};
    };

    switch (type.kind()) {
        case LanguageKeyword::enum_array:
            RETURN_IF_ERROR(follow(graph.enum_arrays.value_type[type]));

            break;
        case LanguageKeyword::record: {
            for (auto const id : graph.records.members[type]) {
                RETURN_IF_ERROR(follow(graph.children.type[id]));
            }
            break;
        }
        case LanguageKeyword::tagged_union:
            RETURN_IF_ERROR(follow(graph.children.type[graph.tagged_unions.tag[type]]));

            for (auto const id : graph.tagged_unions.cases[type]) {
                RETURN_IF_ERROR(follow(graph.children.type[id]));
            }
            break;

        default:
            break;
    }

    return {};
}

auto TypeGraph::register_type(LanguageKeyword kind) -> TypeId {
    switch (kind) {
        case LanguageKeyword::enum_: {
            auto& rows{enums};
            rows.signedness.push_back(EnumSignedness::unspecified);
            detail::append_defaults(rows.description,
                                    rows.values,
                                    rows.contiguous_groups,
                                    rows.count,
                                    rows.bit_width,
                                    rows.enum_array,
                                    rows.helpers);
            break;
        }
        case LanguageKeyword::enum_array: {
            auto& rows{enum_arrays};

            detail::append_defaults(
                rows.s7_projection, rows.field_names, rows.index_type, rows.value_type);
            break;
        }
        case LanguageKeyword::record: {
            auto& rows{records};
            rows.comparison.push_back(lispb::LanguageKeyword::none);
            detail::append_defaults(rows.packed,
                                    rows.bits,
                                    rows.invalid_value,
                                    rows.bit_order,
                                    rows.constraint_policy,
                                    rows.generate_member_names,
                                    rows.constructor,
                                    rows.readers,
                                    rows.fields,
                                    rows.arguments,
                                    rows.s7_projection,
                                    rows.members,
                                    rows.groups,
                                    rows.export_specifier,
                                    rows.functions);
            break;
        }
        case LanguageKeyword::tagged_union: {
            auto& rows{tagged_unions};

            detail::append_defaults(rows.tag, rows.cases, rows.bits, rows.export_specifier);
            break;
        }
        case LanguageKeyword::table: {
            auto& rows{soas};

            detail::append_defaults(rows.members,
                                    rows.export_specifier,
                                    rows.functions,
                                    rows.mutable_view_functions,
                                    rows.using_declarations,
                                    rows.equivalent_type,
                                    rows.equivalent_constructor,
                                    rows.field_mask_name,
                                    rows.field_enum_name,
                                    rows.const_view_functions);
            break;
        }
        case LanguageKeyword::facade: {
            auto& rows{facades};
            rows.bind_access.push_back(lispb::LanguageKeyword::public_);
            rows.method_access.push_back(lispb::LanguageKeyword::public_);
            rows.target_access.push_back(lispb::LanguageKeyword::private_);
            rows.friend_kind.push_back(lispb::LanguageKeyword::class_);
            detail::append_defaults(rows.target_type,
                                    rows.target_member_name,
                                    rows.methods,
                                    rows.validation_lines,
                                    rows.validation_dependencies,
                                    rows.export_specifier,
                                    rows.friends,
                                    rows.definitions_in_source,
                                    rows.reference_target);
            break;
        }
        case LanguageKeyword::integer_scalar: {
            auto& rows{integer_scalars};

            detail::append_defaults(rows.operators, rows.relationship);
            break;
        }
        default:
            break;
    }
    return types_.emplace_back(kind, bases_[std::to_underlying(kind)]++);
}

void TypeGraph::finish_registration() {
    std::uint32_t offset{};
    for (auto& base : bases_) {
        auto const count{base};
        base = offset;
        offset += count;
    }
    names_.resize(types_.size());
}

auto TypeGraph::index(TypeId const id) const -> std::uint32_t {
    assert(is_valid(id));
    auto const row{bases_[std::to_underlying(id.kind())] + id.index()};
    assert(row < slot_count());
    return row;
}

auto TypeGraph::name(TypeId const id) const -> StringId {
    return names_[index(id)];
}

auto TypeGraph::module_settings(ModuleHandle id) const -> ModuleSettingsId {
    switch (id.kind()) {
        case LanguageKeyword::export_cpp:
            return output_groups.settings[id];
        case LanguageKeyword::settings_module:
            return settings_modules.settings[id];
        default:
            assert(false);

            std::unreachable();
    }
}

}
