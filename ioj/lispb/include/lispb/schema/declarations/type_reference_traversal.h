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
    using Result = DiagnosticId;

    using Category = TypeReferenceCategory;
    using Part = TypeReferencePart;
    using Kind = TypeReferenceKind;

    auto role = [](Category category, StringId subject = {}, std::uint32_t index = 0) {
        return TypeReferenceRole{.category = category, .subject = subject, .index = index};
    };
    auto optional = [&](TypeReferenceRole location,
                        std::optional<TypeRefId> reference,
                        Kind kind = Kind::ordinary) -> DiagnosticId {
        using Result = DiagnosticId;

        if (reference) {
            RETURN_IF_ERROR(visit(location, *reference, kind));
        }
        return {};
    };
    auto relationship = [&](TypeReferenceRole location,
                            std::optional<SemanticRelationId> relation) -> DiagnosticId {
        using Result = DiagnosticId;

        if (relation) {
            location.part = Part::relationship;
            RETURN_IF_ERROR(
                visit(location, store.semantic_relations.target[*relation], Kind::ordinary));
        }
        return {};
    };
    auto functions = [&](auto const& columns, Category category, auto methods) -> DiagnosticId {
        using Result = DiagnosticId;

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
            RETURN_IF_ERROR(visit(location, columns.return_type[method], kind));

            location.part = Part::parameter;
            for (auto const parameter : store.items(columns.parameters[method])) {
                location.parameter = store.parameters.name[parameter];
                auto const parameter_kind{kind != Kind::ordinary &&
                                                  store.parameters.default_value[parameter]
                                              ? Kind::complete_definition
                                              : kind};
                RETURN_IF_ERROR(visit(location, store.parameters.type[parameter], parameter_kind));
            }
            if constexpr (requires { columns.trailing_return_type; }) {
                location.part = Part::trailing_return;
                location.parameter = {};
                RETURN_IF_ERROR(optional(location, columns.trailing_return_type[method], kind));
            }
        }
        return {};
    };
    auto children = [&](auto const& columns, auto items, Category category) -> DiagnosticId {
        using Result = DiagnosticId;

        std::uint32_t index{};
        for (auto const child : store.items(items)) {
            auto location{role(category, columns.name[child], index++)};
            RETURN_IF_ERROR(visit(location, columns.type[child], Kind::ordinary));

            if constexpr (requires { columns.enum_accessor; }) {
                if (auto const key{columns.enum_accessor[child]}) {
                    auto key_location{location};
                    key_location.part = Part::enum_accessor;
                    RETURN_IF_ERROR(visit(key_location, key->enumeration, Kind::ordinary));
                }
            }
            if constexpr (requires { columns.relationship; }) {
                RETURN_IF_ERROR(relationship(location, columns.relationship[child]));
            }
        }
        return {};
    };

    switch (declaration.kind()) {
        case LanguageKeyword::enum_array:
            RETURN_IF_ERROR(visit(
                role(Category::index), store.enum_arrays.index_type[declaration], Kind::ordinary));

            RETURN_IF_ERROR(visit(
                role(Category::value), store.enum_arrays.value_type[declaration], Kind::ordinary));

            break;
        case LanguageKeyword::facade:
            RETURN_IF_ERROR(visit(
                role(Category::target), store.facades.target_type[declaration], Kind::ordinary));

            RETURN_IF_ERROR(functions(
                store.facade_methods, Category::method, store.facades.methods[declaration]));

            break;
        case LanguageKeyword::integer_scalar:
            RETURN_IF_ERROR(relationship(role(Category::value),
                                         store.integer_scalars.relationship[declaration]));

            break;
        case LanguageKeyword::record:
            RETURN_IF_ERROR(children(
                store.child_occurrences, store.records.members[declaration], Category::member));

            RETURN_IF_ERROR(functions(
                store.functions, Category::function, store.records.functions[declaration]));

            break;
        case LanguageKeyword::table:
            RETURN_IF_ERROR(
                children(store.soa_members, store.soas.members[declaration], Category::member));

            RETURN_IF_ERROR(
                functions(store.functions, Category::function, store.soas.functions[declaration]));

            RETURN_IF_ERROR(
                optional(role(Category::equivalent_type), store.soas.equivalent_type[declaration]));

            RETURN_IF_ERROR(functions(store.functions,
                                      Category::const_view_function,
                                      store.soas.const_view_functions[declaration]));

            RETURN_IF_ERROR(functions(store.functions,
                                      Category::view_function,
                                      store.soas.mutable_view_functions[declaration]));

            break;
        case LanguageKeyword::tagged_union: {
            RETURN_IF_ERROR(visit(role(Category::discriminant),
                                  store.tagged_unions.tag_type[declaration],
                                  Kind::ordinary));

            std::uint32_t index{};
            for (auto const child : store.items(store.tagged_unions.cases[declaration])) {
                auto const location{
                    role(Category::alternative, store.child_occurrences.name[child], index++)};
                if (auto const type{store.child_occurrences.type[child]}; type.value != 0) {
                    RETURN_IF_ERROR(visit(location, type, Kind::ordinary));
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
