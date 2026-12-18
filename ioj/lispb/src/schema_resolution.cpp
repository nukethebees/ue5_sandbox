#include "schema_analysis.h"

#include <lispb/child_occurrences.h>
#include <lispb/declaration_indices.h>
#include <lispb/declaration_schema.h>
#include <lispb/diagnostics.h>
#include <lispb/enum_signedness.h>
#include <lispb/enumerators.h>
#include <lispb/enums.h>
#include <lispb/error_or.h>
#include <lispb/indices.h>
#include <lispb/integer_scalars.h>
#include <lispb/language_keyword.h>
#include <lispb/record_fields.h>
#include <lispb/records.h>
#include <lispb/schema_indices.h>
#include <lispb/schema_range.h>
#include <lispb/semantic_relations.h>
#include <lispb/settings.h>
#include <lispb/soa_columns.h>
#include <lispb/soa_types.h>
#include <lispb/soas.h>
#include <lispb/strings.h>
#include <lispb/syntax_indices.h>
#include <lispb/tagged_unions.h>
#include <lispb/type_graph.h>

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
    semantics.settings_.resize(semantics.settings.name.size());

    RETURN_IF_ERROR(check_cycles(Edges::tables));
    for (auto type : types.types()) {
        RETURN_IF_ERROR(resolve_definition(type));
    }

    RETURN_IF_ERROR(resolve_settings());
    RETURN_IF_ERROR(check_cycles(Edges::aggregate));
    ASSIGN_OR_RETURN(types.bit_layouts_, resolve_bit_layouts(diagnostics, types, aggregate_order));
    return {};
}

auto SchemaAnalyzer::str(StringId id) const -> std::string {
    return std::string{diagnostics.strings().view(id)};
}
auto SchemaAnalyzer::declaration_name(TypeId id) const -> std::string {
    return str(types.name(id));
}

auto SchemaAnalyzer::validate_enum_array(TypeId array) -> DiagnosticId {

    auto const& arrays{types.enum_arrays};
    auto const name{str(types.name(array))};

    auto const context{std::format("Enum-array '{}'", name)};

    auto const index{arrays.index_type[array]};
    auto const source{index.type};
    if (source.kind() != LanguageKeyword::enum_ || !types.enums.enum_array[source] ||
        !index.plain()) {
        return diagnostics.add<DiagnosticKind::index_must_be_an_enum_with_enum_array_true>({},
                                                                                           context);
    }

    auto const value{arrays.value_type[array]};
    if (value.type.kind() == LanguageKeyword::enum_array) {
        return diagnostics.add<DiagnosticKind::cannot_contain_another_enum_array>({}, context);
    }

    return {};
}

auto SchemaAnalyzer::validate_tagged_union(TypeId owner) -> DiagnosticId {
    auto const& unions{types.tagged_unions};
    auto const name{str(types.name(owner))};

    auto const tag{types.children.type.type(unions.tag[owner])};
    auto const& domains{types.enums};

    auto const cases{unions.cases[owner]};
    auto const& index{domains.indices[tag]};
    if (!index.unique_codes || !index.nonnegative) {
        return diagnostics
            .add<DiagnosticKind::tagged_union_needs_unique_nonnegative_numeric_tag_codes>({}, name);
    }

    auto const values{types.enums.values[tag]};
    auto const count{values.size()};

    for (std::size_t ordinal{}; ordinal < count; ++ordinal) {
        if (index.live_ordinals[ordinal] != (ordinal < cases.size())) {
            return diagnostics.add<DiagnosticKind::tagged_union_must_have_one_case_per_live_tag>(
                {}, name, str(types.enumerators.name[values[ordinal]]));
        }
    }

    if (domains.signedness[tag] == EnumSignedness::signed_) {
        return diagnostics.add<DiagnosticKind::tagged_union_requires_an_unsigned_tag>({}, name);
    }

    return {};
}

auto SchemaAnalyzer::validate_integer_scalar(lispb::TypeId const& scalar) -> DiagnosticId {
    auto const& representations{types.integer_scalars};
    auto const ctx{std::format("Integer scalar '{}'", str(types.name(scalar)))};

    if (representations.relationship[scalar].has_value()) {

        auto const relation_kind{
            types.semantic_relations.kind[*representations.relationship[scalar]]};
        if (is_schema_relation_unsigned_index_relation(relation_kind) &&
            types.integer_scalars.signedness[scalar]) {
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
        auto const target{types.semantic_relations.target[*source]};
        if (target == TypeId::boolean() || target.kind() == LanguageKeyword::external_type) {
            return diagnostics
                .add<DiagnosticKind::relationship_target_must_resolve_to_a_declared_semantic_type>(
                    {}, ctx, declaration_name(target));
        }
    }
    return {};
}

auto SchemaAnalyzer::enum_array_field_names(TypeId enumeration) -> ErrorOr<std::vector<StringId>> {
    using Result = ErrorOr<std::vector<StringId>>;

    auto const values{types.enums.values[enumeration]};
    auto const& enumerators{types.enumerators};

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
            return relationship(types.integer_scalars.relationship[type], "Integer scalar");
        case LanguageKeyword::enum_array: {
            RETURN_IF_ERROR(validate_enum_array(type));
            auto& arrays{types.enum_arrays};
            if (arrays.s7_projection[type]) {
                ASSIGN_OR_RETURN(arrays.field_names[type],
                                 enum_array_field_names(arrays.index_type.type(type)));
            }
            return {};
        }
        case LanguageKeyword::tagged_union:
            return validate_tagged_union(type);
        case LanguageKeyword::record:
            return resolve_record(type);
        case LanguageKeyword::table:
            for (auto member : types.soas.members[type]) {
                auto const& columns{types.soa_columns};
                if (columns.relationship[member]) {
                    RETURN_IF_ERROR(relationship(columns.relationship[member],
                                                 std::format("SOA '{}' member '{}'",
                                                             declaration_name(type),
                                                             str(columns.name[member]))));
                }
            }
            for (auto methods : {semantics.soas.functions[type],
                                 semantics.soas.const_view_functions[type],
                                 semantics.soas.mutable_view_functions[type]}) {
                for (auto method : methods) {
                    RETURN_IF_ERROR(resolve_soa_body(type, method));
                }
            }
            return {};
        default:
            return {};
    }
}

auto SchemaAnalyzer::resolve_settings() -> DiagnosticId {
    auto const& settings{semantics.settings};
    auto const& fields{types.records.fields};
    for (auto const& module : requests.settings) {
        auto const state{module.storage};
        if (state.kind() != LanguageKeyword::record) {
            return diagnostics.add<
                DiagnosticKind::declare_the_settings_storage_record_before_the_settings_module>(
                module.span);
        }

        for (auto setting : module.settings) {
            auto const group{fields[state].find(settings.category[setting])};
            if (!group || group->storage.value) {
                return diagnostics
                    .add<DiagnosticKind::setting_category_has_no_matching_state_record_member>(
                        settings.span[setting]);
            }

            auto const category{types.children.type.type(group->member)};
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

            auto const owner{field->storage.value ? types.children.type.type(field->storage)
                                                  : category};
            semantics.settings_[setting] = {*field, owner};
        }
    }

    return {};
}

auto SchemaAnalyzer::check_cycles(Edges edges) -> DiagnosticId {
    using Result = DiagnosticId;

    std::vector<std::uint8_t> states(types.slot_count());
    std::vector<TypeId> path;
    auto visit = [&](auto&& self, TypeId type) -> DiagnosticId {
        using Result = DiagnosticId;

        auto& state{states[types.index(type)]};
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

    for (auto type : types.types()) {
        RETURN_IF_ERROR(visit(visit, type));
    }

    return {};
}

auto SchemaAnalyzer::resolve_table(TypeId type, auto follow) -> DiagnosticId {
    using Result = DiagnosticId;

    if (type.kind() != LanguageKeyword::table) {
        return {};
    }

    auto const& members{types.soa_columns};
    auto const schema{type};

    auto& table{types.tables_[schema]};
    table.mapped = is_valid(types.soas.equivalent_type.type(schema));
    std::set<std::string> leaves;
    auto append = [&](TableColumn column) -> DiagnosticId {
        auto const member{column.path.back()};
        auto const& name{column.name};
        if (!is_valid(types.nested(member)) && !leaves.insert(name).second) {
            return diagnostics.add<DiagnosticKind::single_allocation_flattened_leaf_name_collision>(
                {}, name);
        }

        table.columns.push_back(std::move(column));
        return {};
    };

    for (auto member : types.soas.members[schema]) {
        auto const name{members.name[member]};
        if (!table.direct.emplace(name, member).second) {
            return diagnostics.add<DiagnosticKind::contains_duplicate_name>(
                {}, std::format("Table '{}' columns", str(types.name(schema))), str(name));
        }

        if (members.mask_field[member]) {
            table.mask_members.push_back(member);
        }

        table.mapped &= members.equivalent_member[member].has_value();
        auto const child{types.nested(member)};
        RETURN_IF_ERROR(append({str(name), {member}}));
        if (is_valid(child)) {
            RETURN_IF_ERROR(follow(child));
            auto const& nested{types.table(child)};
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

    auto follow = [&](TypeExpression reference) -> DiagnosticId {
        using Result = DiagnosticId;

        if (is_valid(reference.type) && reference.by_value()) {
            RETURN_IF_ERROR(visit(reference.type));
        }

        return {};
    };

    switch (type.kind()) {
        case LanguageKeyword::enum_array:
            RETURN_IF_ERROR(follow(types.enum_arrays.value_type[type]));

            break;
        case LanguageKeyword::record: {
            for (auto const id : types.records.members[type]) {
                RETURN_IF_ERROR(follow(types.children.type[id]));
            }
            break;
        }
        case LanguageKeyword::tagged_union:
            RETURN_IF_ERROR(follow(types.children.type[types.tagged_unions.tag[type]]));

            for (auto const id : types.tagged_unions.cases[type]) {
                RETURN_IF_ERROR(follow(types.children.type[id]));
            }
            break;

        default:
            break;
    }

    return {};
}

}
