#pragma once

#include <lispb/indices.h>
#include <lispb/schema/declarations/child_occurrence_kind.h>
#include <lispb/schema/declarations/declaration_handle.h>
#include <lispb/schema/declarations/declaration_kind.h>
#include <lispb/schema/declarations/declarations.h>
#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/declarations/schema_range.h>
#include <lispb/schema/declarations/type_reference_category.h>
#include <lispb/schema/declarations/type_reference_kind.h>
#include <lispb/schema/declarations/type_reference_part.h>
#include <lispb/schema/declarations/type_reference_role.h>

#include <cstdint>
#include <optional>

namespace lispb::codegen {

template <typename Visitor>
void visit_type_references(Declarations const& store,
                           DeclarationHandle declaration,
                           Visitor&& visit) {
    using Category = TypeReferenceCategory;
    using Part = TypeReferencePart;
    using Kind = TypeReferenceKind;

    auto role = [](Category category, StringId subject = {}, std::uint32_t index = 0) {
        return TypeReferenceRole{.category = category, .subject = subject, .index = index};
    };
    auto optional = [&](TypeReferenceRole location,
                        std::optional<TypeRefId> reference,
                        Kind kind = Kind::ordinary) {
        if (reference) {
            visit(location, *reference, kind);
        }
    };
    auto relationship = [&](TypeReferenceRole location,
                            std::optional<SemanticRelationId> relation) {
        if (relation) {
            location.part = Part::relationship;
            visit(location, store.semantic_relations.target[*relation], Kind::ordinary);
        }
    };
    auto functions = [&](auto const& columns, Category category, auto methods) {
        std::uint32_t index{};
        for (auto const method : store.items(methods)) {
            auto location{role(category, columns.name[method], index++)};
            auto kind{Kind::ordinary};
            if constexpr (requires { columns.body_lines; }) {
                kind = (columns.body_lines[method].empty() && !columns.append_columns[method]) ||
                               columns.definition_in_source[method]
                         ? Kind::function_declaration
                         : Kind::function_definition;
            }
            location.part = Part::return_type;
            visit(location, columns.return_type[method], kind);

            location.part = Part::parameter;
            for (auto const parameter : store.items(columns.parameters[method])) {
                location.parameter = store.parameters.name[parameter];
                auto const parameter_kind{kind != Kind::ordinary &&
                                                  store.parameters.default_value[parameter]
                                              ? Kind::complete_definition
                                              : kind};
                visit(location, store.parameters.type[parameter], parameter_kind);
            }
            if constexpr (requires { columns.trailing_return_type; }) {
                location.part = Part::trailing_return;
                location.parameter = {};
                optional(location, columns.trailing_return_type[method], kind);
            }
        }
    };
    auto children = [&](auto const& columns, auto items, Category category) {
        std::uint32_t index{};
        for (auto const child : store.items(items)) {
            auto location{role(category, columns.name[child], index++)};
            if constexpr (requires { columns.case_label; }) {
                if (columns.kind[child] == ChildOccurrenceKind::reserved) {
                    continue;
                }
            }
            visit(location, columns.type[child], Kind::ordinary);
            if constexpr (requires { columns.enum_accessor; }) {
                if (auto const key{columns.enum_accessor[child]}) {
                    auto key_location{location};
                    key_location.part = Part::enum_accessor;
                    visit(key_location, key->enumeration, Kind::ordinary);
                }
            }
            if constexpr (requires { columns.relationship; }) {
                relationship(location, columns.relationship[child]);
            }
        }
    };
    auto projection = [&](auto const& columns) {
        if (auto const& cpp{columns.cpp_projection[declaration]}; cpp && cpp->storage.value != 0) {
            visit(role(Category::storage), cpp->storage, Kind::ordinary);
        }
    };
    auto source = [&](auto const& columns) {
        visit(role(Category::source), columns.source[declaration], Kind::ordinary);
    };

    switch (declaration.kind()) {
        case DeclarationKind::enumeration:
            projection(store.enums);
            optional(role(Category::underlying_type), store.enums.underlying_type[declaration]);
            break;
        case DeclarationKind::facade:
            visit(role(Category::target), store.facades.target_type[declaration], Kind::ordinary);
            functions(store.facade_methods, Category::method, store.facades.methods[declaration]);
            break;
        case DeclarationKind::fixed_point:
            projection(store.fixed_points);
            break;
        case DeclarationKind::integer_scalar:
            projection(store.integer_scalars);
            relationship(role(Category::value), store.integer_scalars.relationship[declaration]);
            break;
        case DeclarationKind::integer_varint:
            projection(store.integer_varints);
            source(store.integer_varints);
            break;
        case DeclarationKind::linear_quantized:
            projection(store.linear_quantizeds);
            source(store.linear_quantizeds);
            break;
        case DeclarationKind::mini_float:
            projection(store.mini_floats);
            break;
        case DeclarationKind::optional_presence_bit:
            projection(store.optional_presence_bits);
            source(store.optional_presence_bits);
            break;
        case DeclarationKind::optional_sentinel:
            projection(store.optional_sentinels);
            source(store.optional_sentinels);
            break;
        case DeclarationKind::record:
            projection(store.records);
            children(store.child_occurrences, store.records.members[declaration], Category::member);
            functions(store.functions, Category::function, store.records.functions[declaration]);
            break;
        case DeclarationKind::soa:
            children(store.soa_members, store.soas.members[declaration], Category::member);
            functions(store.functions, Category::function, store.soas.functions[declaration]);
            optional(role(Category::equivalent_type), store.soas.equivalent_type[declaration]);
            functions(store.functions,
                      Category::const_view_function,
                      store.soas.const_view_functions[declaration]);
            functions(store.functions,
                      Category::view_function,
                      store.soas.mutable_view_functions[declaration]);
            break;
        case DeclarationKind::union_type:
            projection(store.unions);
            children(store.child_occurrences,
                     store.unions.alternatives[declaration],
                     Category::alternative);
            break;
        case DeclarationKind::tagged_union: {
            projection(store.tagged_unions);
            visit(role(Category::discriminant),
                  store.tagged_unions.tag_type[declaration],
                  Kind::ordinary);
            std::uint32_t index{};
            for (auto const child : store.items(store.tagged_unions.cases[declaration])) {
                auto const location{
                    role(Category::alternative, store.child_occurrences.name[child], index++)};
                if (auto const type{store.child_occurrences.type[child]}; type.value != 0) {
                    visit(location, type, Kind::ordinary);
                }
            }
            break;
        }
    }
}

} // namespace lispb::codegen
