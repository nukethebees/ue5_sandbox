#pragma once

#include <lispb/error_or.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/schema/declarations/declaration_handle.h>
#include <lispb/schema/declarations/declarations.h>
#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/declarations/schema_range.h>
#include <lispb/schema/declarations/type_reference_category.h>
#include <lispb/schema/declarations/type_reference_kind.h>
#include <lispb/schema/declarations/type_reference_part.h>
#include <lispb/schema/declarations/type_reference_role.h>

#include <cstdint>
#include <optional>

namespace lispb {

template <typename Visitor>
auto visit_type_references(Declarations const& store,
                           DeclarationHandle declaration,
                           Visitor&& visit) -> DiagnosticId {
    using Category = TypeReferenceCategory;
    using Part = TypeReferencePart;
    using Kind = TypeReferenceKind;

    auto role = [](Category category, StringId subject = {}, std::uint32_t index = 0) {
        return TypeReferenceRole{.category = category, .subject = subject, .index = index};
    };
    auto optional = [&](TypeReferenceRole location,
                        std::optional<TypeRefId> reference,
                        Kind kind = Kind::ordinary) -> DiagnosticId {
        if (reference) {
            if (auto error{visit(location, *reference, kind)}; error.value) {
                return error;
            }
        }
        return {};
    };
    auto relationship = [&](TypeReferenceRole location,
                            std::optional<SemanticRelationId> relation) -> DiagnosticId {
        if (relation) {
            location.part = Part::relationship;
            if (auto error{
                    visit(location, store.semantic_relations.target[*relation], Kind::ordinary)};
                error.value) {
                return error;
            }
        }
        return {};
    };
    auto functions = [&](auto const& columns, Category category, auto methods) -> DiagnosticId {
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
            if (auto error{visit(location, columns.return_type[method], kind)}; error.value) {
                return error;
            }

            location.part = Part::parameter;
            for (auto const parameter : store.items(columns.parameters[method])) {
                location.parameter = store.parameters.name[parameter];
                auto const parameter_kind{kind != Kind::ordinary &&
                                                  store.parameters.default_value[parameter]
                                              ? Kind::complete_definition
                                              : kind};
                if (auto error{visit(location, store.parameters.type[parameter], parameter_kind)};
                    error.value) {
                    return error;
                }
            }
            if constexpr (requires { columns.trailing_return_type; }) {
                location.part = Part::trailing_return;
                location.parameter = {};
                if (auto error{optional(location, columns.trailing_return_type[method], kind)};
                    error.value) {
                    return error;
                }
            }
        }
        return {};
    };
    auto children = [&](auto const& columns, auto items, Category category) -> DiagnosticId {
        std::uint32_t index{};
        for (auto const child : store.items(items)) {
            auto location{role(category, columns.name[child], index++)};
            if (auto error{visit(location, columns.type[child], Kind::ordinary)}; error.value) {
                return error;
            }

            if constexpr (requires { columns.enum_accessor; }) {
                if (auto const key{columns.enum_accessor[child]}) {
                    auto key_location{location};
                    key_location.part = Part::enum_accessor;
                    if (auto error{visit(key_location, key->enumeration, Kind::ordinary)};
                        error.value) {
                        return error;
                    }
                }
            }
            if constexpr (requires { columns.relationship; }) {
                if (auto error{relationship(location, columns.relationship[child])}; error.value) {
                    return error;
                }
            }
        }
        return {};
    };

    switch (declaration.kind()) {
        case LanguageKeyword::enum_array:
            if (auto error{visit(role(Category::index),
                                 store.enum_arrays.index_type[declaration],
                                 Kind::ordinary)};
                error.value) {
                return error;
            }

            if (auto error{visit(role(Category::value),
                                 store.enum_arrays.value_type[declaration],
                                 Kind::ordinary)};
                error.value) {
                return error;
            }

            break;
        case LanguageKeyword::facade:
            if (auto error{visit(role(Category::target),
                                 store.facades.target_type[declaration],
                                 Kind::ordinary)};
                error.value) {
                return error;
            }

            if (auto error{functions(
                    store.facade_methods, Category::method, store.facades.methods[declaration])};
                error.value) {
                return error;
            }

            break;
        case LanguageKeyword::integer_scalar:
            if (auto error{relationship(role(Category::value),
                                        store.integer_scalars.relationship[declaration])};
                error.value) {
                return error;
            }

            break;
        case LanguageKeyword::record:
            if (auto error{children(
                    store.child_occurrences, store.records.members[declaration], Category::member)};
                error.value) {
                return error;
            }

            if (auto error{functions(
                    store.functions, Category::function, store.records.functions[declaration])};
                error.value) {
                return error;
            }

            break;
        case LanguageKeyword::table:
            if (auto error{
                    children(store.soa_members, store.soas.members[declaration], Category::member)};
                error.value) {
                return error;
            }

            if (auto error{functions(
                    store.functions, Category::function, store.soas.functions[declaration])};
                error.value) {
                return error;
            }

            if (auto error{optional(role(Category::equivalent_type),
                                    store.soas.equivalent_type[declaration])};
                error.value) {
                return error;
            }

            if (auto error{functions(store.functions,
                                     Category::const_view_function,
                                     store.soas.const_view_functions[declaration])};
                error.value) {
                return error;
            }

            if (auto error{functions(store.functions,
                                     Category::view_function,
                                     store.soas.mutable_view_functions[declaration])};
                error.value) {
                return error;
            }

            break;
        case LanguageKeyword::tagged_union: {
            if (auto error{visit(role(Category::discriminant),
                                 store.tagged_unions.tag_type[declaration],
                                 Kind::ordinary)};
                error.value) {
                return error;
            }

            std::uint32_t index{};
            for (auto const child : store.items(store.tagged_unions.cases[declaration])) {
                auto const location{
                    role(Category::alternative, store.child_occurrences.name[child], index++)};
                if (auto const type{store.child_occurrences.type[child]}; type.value != 0) {
                    if (auto error{visit(location, type, Kind::ordinary)}; error.value) {
                        return error;
                    }
                }
            }
            break;
        }
        default:
            break;
    }
    return {};
}

} // namespace lispb
