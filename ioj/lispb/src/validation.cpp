#include "validation.h"

#include "soa_body.h"
#include <ioj/enum_traits.h>
#include <ioj/expected.h>

#include <lispb/cpp/cpp_types.h>
#include <lispb/cpp/identifiers.h>
#include <lispb/cpp/indices.h>
#include <lispb/diagnostics.h>
#include <lispb/fixed_width_integer_types.h>
#include <lispb/identifier_spelling.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/path_utils.h>
#include <lispb/schema/declarations/declaration_schema.h>
#include <lispb/schema/declarations/declarations.h>
#include <lispb/schema/declarations/enum_schemas.h>
#include <lispb/schema/declarations/enumerator_schemas.h>
#include <lispb/schema/declarations/external_scalar_kind.h>
#include <lispb/schema/declarations/facade_method_schemas.h>
#include <lispb/schema/declarations/facade_schemas.h>
#include <lispb/schema/declarations/function_schemas.h>
#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/declarations/integer_scalar_schemas.h>
#include <lispb/schema/declarations/manifest.h>
#include <lispb/schema/declarations/module_handle.h>
#include <lispb/schema/declarations/module_settings_store.h>
#include <lispb/schema/declarations/normal_module_schemas.h>
#include <lispb/schema/declarations/packed_integer_value.h>
#include <lispb/schema/declarations/packed_named_code_schemas.h>
#include <lispb/schema/declarations/parameter_schemas.h>
#include <lispb/schema/declarations/physical_type_form.h>
#include <lispb/schema/declarations/record_schemas.h>
#include <lispb/schema/declarations/registered_types.h>
#include <lispb/schema/declarations/schema_range.h>
#include <lispb/schema/declarations/schema_version.h>
#include <lispb/schema/declarations/semantic_relation_schemas.h>
#include <lispb/schema/declarations/setting_category_schemas.h>
#include <lispb/schema/declarations/setting_control_schemas.h>
#include <lispb/schema/declarations/setting_schemas.h>
#include <lispb/schema/declarations/settings_module_schemas.h>
#include <lispb/schema/declarations/soa_mask_dimension_schemas.h>
#include <lispb/schema/declarations/soa_member_schemas.h>
#include <lispb/schema/declarations/soa_schemas.h>
#include <lispb/schema/declarations/tagged_union_schemas.h>
#include <lispb/schema/declarations/type_refs.h>
#include <lispb/schema/declarations/type_registry.h>
#include <lispb/schema/enum_domains.h>
#include <lispb/schema/enum_signedness.h>
#include <lispb/schema/integer_scalar_types.h>
#include <lispb/schema/record_fields.h>
#include <lispb/schema/type_graph.h>
#include <lispb/strings.h>

#include <algorithm>
#include <cassert>
#include <cctype>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <iterator>
#include <limits>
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

namespace lispb::detail {
namespace {

class Validator {
  public:
    Validator(Manifest const& manifest, lispb::schema::TypeGraph const& graph)
        : manifest_{manifest}
        , graph_{graph}
        , declarations_{manifest.declarations}
        , strings_{declarations_.strings()} {}

    auto text(lispb::StringId id) const -> std::string { return std::string{strings_.view(id)}; }

    auto view(lispb::StringId id) const -> std::string_view { return strings_.view(id); }
    auto resolved_type(TypeRefId id) const -> cpp::CppTypeId {
        auto const occurrence{graph_.resolved(module_, id)};
        auto const& occurrences{graph_.occurrences()};
        return occurrences.cpp_type[occurrences.index(occurrence)];
    }
    auto require_value(Diagnostics& diagnostics, lispb::StringId id, std::string const& ctx)
        -> DiagnosticId {
        if (auto error{require_value(diagnostics, view(id), ctx)}; error.value) {
            return error;
        }
        return {};
    }
    auto require_non_blank_value(Diagnostics& diagnostics,
                                 lispb::StringId id,
                                 std::string const& ctx) -> DiagnosticId {
        if (auto error{require_non_blank_value(diagnostics, view(id), ctx)}; error.value) {
            return error;
        }

        return {};
    }
    auto require_identifier(Diagnostics& diagnostics, lispb::StringId id, std::string const& ctx)
        -> DiagnosticId {
        if (auto error{require_identifier(diagnostics, view(id), ctx)}; error.value) {
            return error;
        }

        return {};
    }
    auto require_qualified_identifier(Diagnostics& diagnostics,
                                      lispb::StringId id,
                                      std::string const& ctx) -> DiagnosticId {
        if (auto error{require_qualified_identifier(diagnostics, view(id), ctx)}; error.value) {
            return error;
        }

        return {};
    }
    auto require_unique_names(Diagnostics& diagnostics,
                              SchemaRange<StringId> names,
                              std::string const& ctx) -> DiagnosticId {
        std::vector<std::string_view> spellings;
        spellings.reserve(names.size());
        for (auto const name : declarations_.items(names)) {
            spellings.push_back(view(name));
        }
        if (auto error{require_unique_names(diagnostics, std::move(spellings), ctx)}; error.value) {
            return error;
        }

        return {};
    }
    auto require_value(Diagnostics& diagnostics, std::string_view value, std::string const& ctx)
        -> DiagnosticId {
        if (value.empty()) {
            return diagnostics.add<DiagnosticKind::must_not_be_empty>({}, ctx);
        }
        return {};
    }

    auto require_non_blank_value(Diagnostics& diagnostics,
                                 std::string_view value,
                                 std::string const& ctx) -> DiagnosticId {
        if (auto error{require_value(diagnostics, value, ctx)}; error.value) {
            return error;
        }

        if (value.find_first_not_of(" \t\r\n") == std::string_view::npos) {
            return diagnostics.add<DiagnosticKind::must_not_be_blank>({}, ctx);
        }
        return {};
    }

    static auto is_reserved_identifier(std::string_view const value) noexcept -> bool {
        return cpp::is_keyword(value) || value == "module" || value == "import" ||
               value.starts_with("__") ||
               (value.size() > 1 && value.front() == '_' &&
                std::isupper(static_cast<unsigned char>(value[1])) != 0);
    }

    auto is_generated_storage_member_name(std::string_view const value) -> bool {
        static constexpr std::string_view names[]{
            "allocated_bytes",
            "apply_permutation",
            "capacity",
            "column_at",
            "column_count",
            "column_types",
            "columns",
            "compact_view_for",
            "const_view",
            "copy_element",
            "copy_elements",
            "data",
            "each_column",
            "equivalent_values",
            "generated_set",
            "has_strided_columns",
            "implementation_type",
            "is_empty",
            "left",
            "memory_resource",
            "nested_at",
            "num",
            "physical_pointers",
            "resolve",
            "resolved_view_for",
            "resolved_view_type",
            "right",
            "slice",
            "soa_schema",
            "sort",
            "stable_sort",
            "validate",
            "view",
            "with_columns",
            "writable_equivalent",
        };
        static_assert(std::ranges::is_sorted(names));
        return std::ranges::binary_search(names, value);
    }

    auto is_generated_mutation_name(std::string_view const value) -> bool {
        static constexpr std::string_view names[]{
            "add",
            "add_defaulted",
            "add_uninitialised",
            "append_from",
            "remove_at_swap",
            "reserve",
            "reset",
            "set",
            "set_num",
            "set_num_uninitialised",
        };
        static_assert(std::ranges::is_sorted(names));
        return std::ranges::binary_search(names, value);
    }

    auto reject_generated_name_collision(Diagnostics& diagnostics,
                                         std::string_view const value,
                                         std::string const& ctx,
                                         bool const include_mutations) -> DiagnosticId {
        if (is_generated_storage_member_name(value) ||
            (include_mutations && is_generated_mutation_name(value))) {
            return diagnostics.add<DiagnosticKind::collides_with_generated_api>({}, ctx, value);
        }
        return {};
    }

    auto require_identifier(Diagnostics& diagnostics,
                            std::string_view value,
                            std::string const& ctx) -> DiagnosticId {
        if (auto error{require_value(diagnostics, value, ctx)}; error.value) {
            return error;
        }

        if (!is_identifier_spelling(value)) {
            return diagnostics.add<DiagnosticKind::must_be_a_cpp_identifier>({}, ctx, value);
        }
        if (is_reserved_identifier(value)) {
            return diagnostics.add<DiagnosticKind::must_not_be_a_reserved_cpp_identifier>(
                {}, ctx, value);
        }
        return {};
    }

    auto require_qualified_identifier(Diagnostics& diagnostics,
                                      std::string_view value,
                                      std::string const& ctx) -> DiagnosticId {
        if (auto error{require_value(diagnostics, value, ctx)}; error.value) {
            return error;
        }

        if (!is_qualified_identifier_spelling(value, [](std::string_view part) noexcept {
                return is_identifier_spelling(part) && !is_reserved_identifier(part);
            })) {
            return diagnostics.add<DiagnosticKind::must_be_a_qualified_cpp_identifier>(
                {}, ctx, value);
        }
        return {};
    }

    auto require_unique_names(Diagnostics& diagnostics,
                              std::vector<std::string> const& names,
                              std::string const& ctx) -> DiagnosticId {
        if (auto error{require_unique_names(
                diagnostics, std::vector<std::string_view>{names.begin(), names.end()}, ctx)};
            error.value) {
            return error;
        }

        return {};
    }

    auto require_unique_names(Diagnostics& diagnostics,
                              std::vector<std::string_view> names,
                              std::string const& ctx) -> DiagnosticId {
        if (names.empty()) {
            return {};
        }
        std::ranges::sort(names);
        if (auto error{require_value(diagnostics, names.front(), ctx)}; error.value) {
            return error;
        }

        if (auto const duplicate{std::ranges::adjacent_find(names)}; duplicate != names.end()) {
            return diagnostics.add<DiagnosticKind::contains_duplicate_name>({}, ctx, *duplicate);
        }
        return {};
    }

    auto validate_type(Diagnostics& diagnostics, TypeRefId reference, std::string const& ctx)
        -> DiagnosticId {
        auto const type{reference};
        if (auto error{require_value(
                diagnostics, text(declarations_.type_refs.name[type]), ctx + " type")};
            error.value) {
            return error;
        }

        if (declarations_.type_refs.nested[type].has_value()) {
            if (auto error{require_value(diagnostics,
                                         *declarations_.type_refs.nested[type],
                                         std::format("{} nested type", ctx))};
                error.value) {
                return error;
            }
        }
        static_cast<void>(graph_.resolved(module_, reference));
        return {};
    }

    auto validate_semantic_relation(Diagnostics& diagnostics,
                                    lispb::SemanticRelationId const& relationship,
                                    std::string const& ctx) -> DiagnosticId {
        if (auto error{validate_type(
                diagnostics, declarations_.semantic_relations.target[relationship], ctx)};
            error.value) {
            return error;
        }

        auto const offset_relation{declarations_.semantic_relations.kind[relationship] ==
                                   lispb::LanguageKeyword::offset_into};
        if (offset_relation != declarations_.semantic_relations.unit[relationship].has_value()) {
            if (offset_relation) {
                return diagnostics.add<DiagnosticKind::offset_into_requires_an_explicit_unit>({},
                                                                                              ctx);
            }
            return diagnostics.add<DiagnosticKind::unit_is_only_valid_for_offset_into>({}, ctx);
        }
        return {};
    }

    auto validate_type_dependency(Diagnostics& diagnostics,
                                  cpp::CppTypes const& types,
                                  cpp::TypeDependencyId const dependency,
                                  std::string const& ctx) -> DiagnosticId {
        if (auto error{require_value(diagnostics,
                                     std::string{types.dependency_spelling(dependency)},
                                     ctx + " spelling")};
            error.value) {
            return error;
        }

        if (auto const header{types.dependency_header(dependency)}) {
            if (auto error{require_value(diagnostics, std::string{*header}, ctx + " header")};
                error.value) {
                return error;
            }
        }
        return {};
    }

    auto validate_export_specifier(Diagnostics& diagnostics,
                                   lispb::StringId const value,
                                   std::string const& ctx) -> DiagnosticId {
        if (value.value != 0) {
            if (auto error{require_identifier(diagnostics, value, ctx)}; error.value) {
                return error;
            }
        }
        return {};
    }

    auto validate_dependency(Diagnostics& diagnostics,
                             lispb::StringId key,
                             TypeRegistry const& types,
                             std::string const& ctx) -> DiagnosticId {
        if (auto error{require_non_blank_value(diagnostics, key, ctx + " dependency")};
            error.value) {
            return error;
        }

        auto const found{types.find(view(key))};
        if (!found ||
            types.cpp_types.dependencies(types.registered.cpp_type[types.registered.index(*found)])
                .empty()) {
            return diagnostics.add<DiagnosticKind::has_unknown_dependency>({}, ctx, text(key));
        }
        return {};
    }

    auto parameter_type_names(Diagnostics& diagnostics,
                              SchemaRange<ParameterId> parameters,
                              TypeRegistry const& types,
                              std::string const& ctx) -> ErrorOr<std::vector<std::string>> {
        using Result = ErrorOr<std::vector<std::string>>;

        auto const& parameter_schemas{declarations_.parameters};
        std::vector<std::string> names;
        std::vector<std::string> type_names;
        bool has_default{};
        for (auto const parameter : declarations_.items(parameters)) {
            auto const name{text(parameter_schemas.name[parameter])};
            names.push_back(name);
            if (auto error{
                    require_identifier(diagnostics, name, std::format("{} parameter name", ctx))};
                error.value) {
                return ioj::err<Result>(FailureId::make(error));
            }

            if (auto error{validate_type(diagnostics,
                                         parameter_schemas.type[parameter],
                                         std::format("{} parameter '{}'", ctx, name))};
                error.value) {
                return ioj::err<Result>(FailureId::make(error));
            }

            type_names.push_back(std::string{
                types.cpp_types.spelling(resolved_type(parameter_schemas.type[parameter]))});
            if (parameter_schemas.default_value[parameter].has_value()) {
                auto const initializer{*parameter_schemas.default_value[parameter]};
                if (auto error{validate_initializer(diagnostics,
                                                    initializer,
                                                    parameter_schemas.type[parameter],
                                                    std::format("{} parameter {}", ctx, name))};
                    error.value) {
                    return ioj::err<Result>(FailureId::make(error));
                }

                if (initializer.kind == InitializerKind::target) {
                    if (auto error{require_non_blank_value(
                            diagnostics,
                            declarations_.initializers.texts[initializer.index],
                            std::format("{} parameter '{}' default", ctx, name))};
                        error.value) {
                        return ioj::err<Result>(FailureId::make(error));
                    }
                }
                has_default = true;
            } else if (has_default) {
                return ioj::err<Result>(
                    diagnostics
                        .add<DiagnosticKind::has_a_non_defaulted_parameter_after_a_defaulted_one>(
                            {}, ctx));
            }
        }
        if (auto error{require_unique_names(diagnostics, names, ctx + " parameters")};
            error.value) {
            return ioj::err<Result>(FailureId::make(error));
        }

        return ioj::ok<Result>(type_names);
    }

    auto signature(lispb::StringId name,
                   std::vector<std::string> const& parameter_types,
                   bool const is_const) -> std::string {
        std::string result{text(name) + "("};
        for (auto const& type : parameter_types) {
            result.append(type).push_back(';');
        }
        result.append(is_const ? ") const" : ")");
        return result;
    }

    auto validate_function(Diagnostics& diagnostics,
                           lispb::FunctionSchemaId const& function,
                           TypeRegistry const& types,
                           std::string const& ctx,
                           std::set<std::string>& signatures,
                           bool const soa_owner = false) -> DiagnosticId {
        auto const& functions{declarations_.functions};
        auto const& type_refs{declarations_.type_refs};

        if (auto const columns{functions.append_columns[function]}) {
            if (!soa_owner || functions.is_static[function] || functions.is_const[function] ||
                functions.is_constexpr[function] || !functions.body_lines[function].empty()) {
                return diagnostics
                    .add<DiagnosticKind::
                             append_columns_requires_a_mutable_owner_function_without_a_body>({},
                                                                                              ctx);
            }
            if (columns->size() != functions.parameters[function].size()) {
                return diagnostics
                    .add<DiagnosticKind::append_columns_requires_one_column_per_parameter>({}, ctx);
            }
            if (auto error{require_unique_names(
                    diagnostics, *columns, std::format("{} append columns", ctx))};
                error.value) {
                return error;
            }

            for (auto const parameter : declarations_.items(functions.parameters[function])) {
                auto const type{declarations_.parameters.type[parameter]};
                auto const occurrence{graph_.resolved(module_, type)};
                auto const& occurrences{graph_.occurrences()};
                auto const form{occurrences.physical_form[occurrences.index(occurrence)]};
                if (form == PhysicalTypeForm::lvalue_reference ||
                    form == PhysicalTypeForm::rvalue_reference) {
                    return diagnostics
                        .add<DiagnosticKind::
                                 append_columns_parameters_must_be_passed_by_value_before_growth>(
                            {}, ctx);
                }
            }
        }
        if (functions.is_constexpr[function] &&
            (functions.body_lines[function].empty() || functions.definition_in_source[function])) {
            return diagnostics
                .add<DiagnosticKind::constexpr_function_requires_a_generated_header_body>({}, ctx);
        }
        if (functions.is_static[function] && functions.is_const[function]) {
            return diagnostics.add<DiagnosticKind::must_not_be_both_static_and_const>({}, ctx);
        }
        if (functions.is_inline[function] && functions.definition_in_source[function]) {
            return diagnostics
                .add<DiagnosticKind::must_not_be_both_inline_and_defined_in_the_source>({}, ctx);
        }
        if (functions.template_parameters[function] && functions.definition_in_source[function]) {
            return diagnostics
                .add<DiagnosticKind::function_templates_must_be_defined_in_the_header>({}, ctx);
        }
        if (functions.template_parameters[function]) {
            if (auto error{require_non_blank_value(diagnostics,
                                                   *functions.template_parameters[function],
                                                   std::format("{} template parameters", ctx))};
                error.value) {
                return error;
            }
        }
        if (functions.requires_clause[function]) {
            if (auto error{require_non_blank_value(diagnostics,
                                                   *functions.requires_clause[function],
                                                   std::format("{} requires clause", ctx))};
                error.value) {
                return error;
            }
        }

        auto const return_type{functions.return_type[function]};
        if (auto error{validate_type(diagnostics, return_type, ctx + " return")}; error.value) {
            return error;
        }

        if (functions.trailing_return_type[function]) {
            if (view(type_refs.name[return_type]) != "auto" ||
                !view(type_refs.suffix[return_type]).empty() || type_refs.nested[return_type]) {
                return diagnostics
                    .add<DiagnosticKind::trailing_return_type_requires_an_auto_return>({}, ctx);
            }
            if (auto error{validate_type(diagnostics,
                                         *functions.trailing_return_type[function],
                                         std::format("{} trailing return", ctx))};
                error.value) {
                return error;
            }
        }
        auto const effective_return{functions.trailing_return_type[function]
                                        ? *functions.trailing_return_type[function]
                                        : return_type};
        auto const result{graph_.resolved(module_, effective_return)};
        auto const& occurrences{graph_.occurrences()};
        auto const occurrence_row{occurrences.index(result)};
        if (functions.append_columns[function] &&
            types.cpp_types.strings().view(occurrences.object_spelling[occurrence_row]) == "void") {
            return diagnostics
                .add<DiagnosticKind::append_columns_must_return_a_row_index_or_row_id>({}, ctx);
        }
        if (functions.is_nodiscard[function] &&
            occurrences.physical_form[occurrence_row] == PhysicalTypeForm::value &&
            types.cpp_types.strings().view(occurrences.object_spelling[occurrence_row]) == "void") {
            return diagnostics.add<DiagnosticKind::nodiscard_function_must_not_return_void>({},
                                                                                            ctx);
        }

        auto parameter_type_names_result{
            parameter_type_names(diagnostics, functions.parameters[function], types, ctx)};
        if (!parameter_type_names_result) {
            return parameter_type_names_result.error();
        }
        if (!signatures
                 .insert(signature(functions.name[function],
                                   (*std::move(parameter_type_names_result)),
                                   functions.is_const[function]))
                 .second) {
            return diagnostics.add<DiagnosticKind::duplicate_signature>({}, ctx);
        }
        for (auto const dependency : declarations_.items(functions.dependencies[function])) {
            if (auto error{validate_dependency(diagnostics, dependency, types, ctx)}; error.value) {
                return error;
            }
        }
        return {};
    }

    auto validate_settings(Diagnostics& diagnostics, lispb::ModuleSettingsId const& settings)
        -> DiagnosticId {
        auto const& modules{declarations_.module_settings_store};

        if (auto error{require_value(diagnostics, text(modules.name[settings]), "Module name")};
            error.value) {
            return error;
        }

        auto emits_cpp{module_.kind() != LanguageKeyword::schema_module};
        if (!emits_cpp) {
            for (auto const declaration : declarations_.expanded_declarations(module_)) {
                emits_cpp = emits_cpp || !generated_cpp_names(declarations_, declaration).empty();
            }
        }
        if (emits_cpp && text(modules.header[settings]).empty()) {
            return diagnostics.add<DiagnosticKind::module_header_must_not_be_empty>(
                {}, text(modules.name[settings]));
        }
        if (modules.source[settings].has_value() && view(*modules.source[settings]).empty()) {
            return diagnostics.add<DiagnosticKind::module_source_must_not_be_empty>(
                {}, text(modules.name[settings]));
        }
        if (modules.namespace_name[settings].has_value()) {
            if (auto error{require_qualified_identifier(
                    diagnostics,
                    *modules.namespace_name[settings],
                    std::format("Module '{}' namespace", text(modules.name[settings])))};
                error.value) {
                return error;
            }
        }
        return {};
    }

    auto validate_initializer(Diagnostics& diagnostics,
                              SchemaInitializer initializer,
                              TypeRefId reference,
                              std::string const& context) -> DiagnosticId {
        if (initializer.kind == InitializerKind::target) {
            return {};
        }
        auto const& types{manifest_.types.cpp_types};
        auto const type{types.unqualified_type(resolved_type(reference))};
        auto const integer{types.integer_type(type)};
        auto const& values{declarations_.initializers};
        auto const kind{initializer.kind};
        if (type == types.std.bool_) {
            if (kind != InitializerKind::boolean) {
                return diagnostics.add<DiagnosticKind::requires_a_boolean_initializer>({}, context);
            }
        } else if (integer.is_valid()) {
            if (kind != InitializerKind::integer) {
                return diagnostics.add<DiagnosticKind::requires_an_integer_initializer>({},
                                                                                        context);
            }
            auto const number{values.integers[initializer.index]};
            auto width_result{integer.width(diagnostics)};
            if (!width_result) {
                return width_result.error();
            }
            auto const bits{static_cast<std::uint32_t>(bit_count((*width_result)))};
            auto const fits{integer.is_signed() ? packed_integer_fits_signed(number, bits)
                                                : packed_integer_fits_unsigned(number, bits)};
            if (!fits) {
                return diagnostics.add<DiagnosticKind::integer_initializer_is_out_of_range>(
                    {}, context);
            }
        } else if (type == types.std.f32 || type == types.std.f64) {
            if (kind != InitializerKind::float64 && kind != InitializerKind::float32 &&
                kind != InitializerKind::integer) {
                return diagnostics.add<DiagnosticKind::requires_a_numeric_initializer>({}, context);
            }
            if (kind == InitializerKind::float64 && type == types.std.f32 &&
                std::abs(values.float64_values[initializer.index]) >
                    std::numeric_limits<float>::max()) {
                return diagnostics.add<DiagnosticKind::initializer_exceeds_float_range>({},
                                                                                        context);
            }
        }
        return {};
    }

    auto validate_enum(Diagnostics& diagnostics, lispb::DeclarationHandle const& schema)
        -> DiagnosticId {
        auto const& enums{declarations_.enums};
        auto const& enumerators{declarations_.enumerators};

        auto const name{text(enums.name[schema])};
        if (auto error{require_identifier(diagnostics, name, "Enum name")}; error.value) {
            return error;
        }

        auto const enum_context{std::format("Enum '{}'", name)};

        auto const& domains{graph_.enum_domains()};
        auto const domain{domains.find(schema)};
        auto const domain_row{domains.index(domain)};
        if (enums.cpp_projection[schema] ||
            enums.signedness[schema] != schema::EnumSignedness::unspecified) {
            if (auto const overflow{domains.overflowing_enumerators.find(domain)};
                overflow != domains.overflowing_enumerators.end()) {
                return diagnostics
                    .add<DiagnosticKind::
                             implicit_value_for_enumerator_overflows_the_supported_integer_range>(
                        {}, enum_context, overflow->second);
            }
            if (domains.minimum_value[domain_row] && !domains.minimum_required_bits[domain_row]) {
                auto const minimum{*domains.minimum_value[domain_row]};
                if (domains.signedness[domain_row] == schema::EnumSignedness::unsigned_ &&
                    minimum.negative) {
                    return diagnostics.add<
                        DiagnosticKind::explicitly_unsigned_enum_domain_contains_negative_value>(
                        {}, enum_context, minimum);
                }
                return diagnostics
                    .add<DiagnosticKind::enum_value_domain_does_not_fit_its_signedness_within_the>(
                        {}, enum_context);
            }
        }
        if (enums.bit_width[schema].has_value()) {
            if (*enums.bit_width[schema] == 0 || *enums.bit_width[schema] > 64) {
                return diagnostics.add<DiagnosticKind::bit_width_must_be_between_1_and_64_bits>(
                    {}, enum_context);
            }
            if (domains.minimum_required_bits[domain_row].has_value() &&
                *domains.minimum_required_bits[domain_row] > *enums.bit_width[schema]) {
                return diagnostics
                    .add<DiagnosticKind::enum_known_value_domain_requires_at_least_bits_but_its>(
                        {},
                        name,
                        *domains.minimum_required_bits[domain_row],
                        *enums.bit_width[schema]);
            }
        }
        auto const helpers{declarations_.items(enums.helpers[schema])};
        for (auto const helper : helpers) {
            if (!is_schema_enum_helper(helper) || std::ranges::count(helpers, helper) != 1) {
                return diagnostics.add<DiagnosticKind::has_an_invalid_or_duplicate_helper>(
                    {}, enum_context);
            }
        }
        if (std::ranges::contains(helpers, lispb::LanguageKeyword::formatter) &&
            !std::ranges::contains(helpers, lispb::LanguageKeyword::to_string)) {
            return diagnostics.add<DiagnosticKind::enum_formatter_requires_the_to_string_helper>(
                {}, name);
        }
        if (enums.values[schema].empty()) {
            return diagnostics.add<DiagnosticKind::must_have_values>({}, enum_context);
        }
        std::vector<std::string> value_names;
        std::vector<std::string> serialized_names;
        auto const enum_values{declarations_.items(enums.values[schema])};
        auto const value_count{enum_values.size()};
        if (std::ranges::contains(helpers, lispb::LanguageKeyword::cycle_next) ||
            std::ranges::contains(helpers, lispb::LanguageKeyword::cycle_previous)) {
            if (value_count == (enums.count[schema] ? 1u : 0u) ||
                domains.distinct_code_count[domain_row] != value_count) {
                return diagnostics
                    .add<DiagnosticKind::enum_cycling_requires_real_values_with_known_unique_codes>(
                        {}, enum_context);
            }
            for (std::size_t index{}; index < value_count; ++index) {
                if (!domains.code(domain, index)) {
                    return diagnostics.add<DiagnosticKind::enum_cycling_requires_known_codes>(
                        {}, enum_context);
                }
            }
        }
        auto const has_string_lookup{
            std::ranges::contains(helpers, lispb::LanguageKeyword::to_string) ||
            std::ranges::contains(helpers, lispb::LanguageKeyword::to_display_string) ||
            std::ranges::contains(helpers, lispb::LanguageKeyword::to_serialized_string)};
        if (has_string_lookup) {
            auto const valid_codes{domains.distinct_code_count[domain_row] == value_count && [&] {
                for (std::size_t index{}; index < value_count; ++index) {
                    auto const code{domains.code(domain, index)};
                    if (!code) {
                        return false;
                    }
                }
                return true;
            }()};
            if (!valid_codes) {
                return diagnostics
                    .add<DiagnosticKind::enum_string_conversions_require_known_unique_codes>({},
                                                                                             name);
            }
        }
        auto const has_serialized_conversion{
            std::ranges::contains(helpers, lispb::LanguageKeyword::to_serialized_string) ||
            std::ranges::contains(helpers, lispb::LanguageKeyword::try_parse_serialized)};
        for (std::size_t index{}; index < value_count; ++index) {
            auto const value{enum_values[index]};
            if (auto error{require_identifier(diagnostics,
                                              text(enumerators.name[value]),
                                              std::format("{} value name", enum_context))};
                error.value) {
                return error;
            }

            value_names.push_back(text(enumerators.name[value]));
            auto const code{domains.code(domain, index)};
            if (auto error{require_unique_names(
                    diagnostics, enumerators.groups[value], enum_context + " enumerator groups")};
                error.value) {
                return error;
            }

            auto const groups{declarations_.items(enumerators.groups[value])};
            for (auto const group : groups) {
                if (auto error{require_identifier(
                        diagnostics, text(group), std::format("{} group name", enum_context))};
                    error.value) {
                    return error;
                }
            }
            if (code) {
                for (std::size_t previous{}; previous < index; ++previous) {
                    if (domains.code(domain, previous) == code &&
                        !std::ranges::is_permutation(
                            groups,
                            declarations_.items(enumerators.groups[enum_values[previous]]))) {
                        return diagnostics.add<
                            DiagnosticKind::
                                aliases_with_the_same_numeric_value_must_have_identical_groups>(
                            {}, enum_context);
                    }
                }
            }
            if (enumerators.display_name[value].has_value()) {
                if (auto error{require_value(diagnostics,
                                             *enumerators.display_name[value],
                                             std::format("{} value '{}' display name",
                                                         enum_context,
                                                         text(enumerators.name[value])))};
                    error.value) {
                    return error;
                }
            }
            if (enumerators.serialized_name[value].has_value()) {
                if (auto error{require_value(diagnostics,
                                             *enumerators.serialized_name[value],
                                             std::format("{} value '{}' serialized name",
                                                         enum_context,
                                                         text(enumerators.name[value])))};
                    error.value) {
                    return error;
                }

                serialized_names.push_back(text(*enumerators.serialized_name[value]));
            } else if (has_serialized_conversion &&
                       (!enums.count[schema].has_value() ||
                        enumerators.name[value] != *enums.count[schema])) {
                return diagnostics.add<DiagnosticKind::value_requires_a_serialized_name>(
                    {}, enum_context, text(enumerators.name[value]));
            }
        }
        if (auto error{require_unique_names(diagnostics, value_names, enum_context + " values")};
            error.value) {
            return error;
        }

        if (auto error{require_unique_names(
                diagnostics, serialized_names, std::format("{} serialized names", enum_context))};
            error.value) {
            return error;
        }

        auto const contiguous_groups{declarations_.items(enums.contiguous_groups[schema])};
        if (auto error{require_unique_names(diagnostics,
                                            enums.contiguous_groups[schema],
                                            std::format("{} contiguous groups", enum_context))};
            error.value) {
            return error;
        }

        for (auto const group : contiguous_groups) {
            if (auto error{require_identifier(
                    diagnostics, text(group), std::format("{} contiguous group", enum_context))};
                error.value) {
                return error;
            }

            auto const context{std::format("{} contiguous group '{}'", enum_context, text(group))};
            bool found{};
            std::vector<PackedIntegerValue> codes;
            for (std::size_t index{}; index < value_count; ++index) {
                auto const value{enum_values[index]};
                auto const member{
                    std::ranges::contains(declarations_.items(enumerators.groups[value]), group)};
                found = found || member;
                if (enums.count[schema] && enumerators.name[value] == *enums.count[schema]) {
                    continue;
                }
                auto const code{domains.code(domain, index)};
                if (!code) {
                    return diagnostics.add<DiagnosticKind::requires_resolved_numeric_codes>(
                        {}, context);
                }
                if (member) {
                    codes.push_back(*code);
                }
            }
            if (!found) {
                return diagnostics.add<DiagnosticKind::is_unknown>({}, context);
            }
            if (codes.empty()) {
                return diagnostics.add<DiagnosticKind::has_no_non_count_members>({}, context);
            }
            std::ranges::sort(codes);
            auto const duplicates{std::ranges::unique(codes)};
            codes.erase(duplicates.begin(), duplicates.end());
            auto const code_count{codes.size()};
            for (std::size_t index{1}; index < code_count; ++index) {
                auto const previous{codes[index - 1]};
                auto const current{codes[index]};
                auto const consecutive{
                    previous.negative
                        ? (previous.magnitude == 1
                               ? current.magnitude == 0
                               : current.negative && current.magnitude == previous.magnitude - 1)
                        : !current.negative &&
                              previous.magnitude != (std::numeric_limits<std::uint64_t>::max)() &&
                              current.magnitude == previous.magnitude + 1};
                if (!consecutive) {
                    return diagnostics.add<DiagnosticKind::has_a_gap_in_its_numeric_values>(
                        {}, context);
                }
            }
        }

        auto count_value{enum_values.end()};
        if (enums.count[schema].has_value()) {
            if (auto error{
                    require_identifier(diagnostics, *enums.count[schema], enum_context + " count")};
                error.value) {
                return error;
            }

            count_value =
                std::find_if(enum_values.begin(), enum_values.end(), [&](auto const value) {
                    return enumerators.name[value] == *enums.count[schema];
                });
            if (count_value == enum_values.end()) {
                return diagnostics.add<DiagnosticKind::count_does_not_name_an_enum_value>(
                    {}, enum_context, text(*enums.count[schema]));
            }
            if (std::next(count_value) != enum_values.end()) {
                return diagnostics.add<DiagnosticKind::count_must_be_the_final_enum_value>(
                    {}, enum_context);
            }
            if (count_value == enum_values.begin()) {
                return diagnostics.add<DiagnosticKind::count_must_follow_at_least_one_value>(
                    {}, enum_context);
            }
        }
        if (enums.enum_array[schema]) {
            if (enums.count[schema].has_value()) {
                return diagnostics
                    .add<DiagnosticKind::enum_array_enum_must_use_its_generated_count_instead_of>(
                        {}, name);
            }

            // Certify direct indexing before emitting the count specialization.
            auto const values{domains.values(domain)};
            auto const domain_value_count{values.size()};
            for (std::size_t index{}; index < domain_value_count; ++index) {
                auto const value{values[index]};
                auto const code{domains.code(domain, index)};
                auto const value_row{enumerators.index(value)};
                auto const value_name{enumerators.name[value_row]};
                if (!code.has_value() || code->negative || code->magnitude != index) {
                    return diagnostics.add<
                        DiagnosticKind::enum_array_enum_value_must_have_the_zero_based_contiguous>(
                        {}, name, text(value_name), index);
                }
            }
        }
        return {};
    }

    auto validate_enum_array(Diagnostics& diagnostics, DeclarationHandle array) -> DiagnosticId {
        auto const& arrays{declarations_.enum_arrays};
        auto const name{text(arrays.name[array])};
        if (auto error{require_identifier(diagnostics, name, "Enum-array name")}; error.value) {
            return error;
        }

        auto const context{std::format("Enum-array '{}'", name)};
        if (auto error{validate_type(diagnostics, arrays.index_type[array], context + " index")};
            error.value) {
            return error;
        }

        if (auto error{validate_type(diagnostics, arrays.value_type[array], context + " value")};
            error.value) {
            return error;
        }

        auto const& occurrences{graph_.occurrences()};
        auto const index{graph_.resolved(module_, arrays.index_type[array])};
        auto const source{graph_.source_declaration(occurrences.type[index])};
        if (!source.value || source.kind() != LanguageKeyword::enum_ ||
            !declarations_.enums.enum_array[source] ||
            occurrences.physical_form[index] != PhysicalTypeForm::value ||
            !occurrences.physical_flags[index].names_semantic_type()) {
            return diagnostics.add<DiagnosticKind::index_must_be_an_enum_with_enum_array_true>(
                {}, context);
        }

        auto const value{graph_.resolved(module_, arrays.value_type[array])};
        if (graph_.definition(occurrences.type[value]).kind() ==
            schema::TypeDefinitionKind::enum_array) {
            return diagnostics.add<DiagnosticKind::cannot_contain_another_enum_array>({}, context);
        }
        return {};
    }

    auto validate_record_groups(Diagnostics& diagnostics, DeclarationHandle record)
        -> DiagnosticId {
        auto const& records{declarations_.records};
        auto const& children{declarations_.child_occurrences};
        auto const members{declarations_.items(records.members[record])};
        auto const groups{declarations_.items(records.groups[record])};
        if (groups.empty()) {
            if (std::ranges::any_of(members, [&](auto member) {
                    return children.member_visibility[member] == MemberVisibility::inline_members;
                })) {
                auto record_fields_result{
                    schema::record_fields(diagnostics, graph_, module_, record)};
                if (!record_fields_result) {
                    return record_fields_result.error();
                }
            }
            return {};
        }

        auto const record_name{text(records.name[record])};
        std::vector<std::string> cpp_names{record_name};
        if (records.packed[record]) {
            cpp_names.emplace_back("Base");
        }
        if (records.constraint_policy[record]) {
            cpp_names.push_back(record_name + "Value");
        }
        for (auto const member : members) {
            cpp_names.push_back(text(children.name[member]));
        }
        for (auto const function : declarations_.items(records.functions[record])) {
            cpp_names.push_back(text(declarations_.functions.name[function]));
        }

        for (auto const& group : groups) {
            auto const name{text(group.name)};
            auto const context{std::format("Record '{}' group '{}'", record_name, name)};
            if (auto error{require_identifier(diagnostics, name, context)}; error.value) {
                return error;
            }

            auto const title{title_case_identifier(name)};
            for (auto const& generated :
                 {title, "Const" + title, "unpack_" + snake_case_type_name(title, false)}) {
                if (auto error{require_identifier(diagnostics, generated, context)}; error.value) {
                    return error;
                }

                if (std::ranges::contains(cpp_names, generated)) {
                    return diagnostics
                        .add<DiagnosticKind::conflicts_with_generated_or_declared_name>(
                            {}, context, generated);
                }
                cpp_names.push_back(generated);
            }

            if (group.members.empty()) {
                return diagnostics.add<DiagnosticKind::must_select_at_least_one_field>({}, context);
            }
            auto record_group_fields_result{
                schema::record_group_fields(diagnostics, graph_, module_, record, group)};
            if (!record_group_fields_result) {
                return record_group_fields_result.error();
            }
        }
        return {};
    }

    auto validate_record(Diagnostics& diagnostics,
                         lispb::DeclarationHandle const& record,
                         TypeRegistry const& types) -> DiagnosticId {
        auto const& records{declarations_.records};
        auto const& members{declarations_.child_occurrences};
        auto const& functions{declarations_.functions};

        if (auto error{require_identifier(diagnostics, text(records.name[record]), "Record name")};
            error.value) {
            return error;
        }

        auto const record_context{std::format("Record '{}'", text(records.name[record]))};
        if (auto error{
                validate_export_specifier(diagnostics,
                                          records.export_specifier[record],
                                          std::format("{} export specifier", record_context))};
            error.value) {
            return error;
        }

        if (records.packed[record] &&
            (records.generate_member_names[record] || records.constraint_policy[record] ||
             !records.functions[record].empty())) {
            return diagnostics
                .add<DiagnosticKind::
                         packed_record_does_not_support_native_record_member_names_constraints>({});
        }
        if (records.s7_projection[record]) {
            auto record_fields_result{schema::record_fields(diagnostics, graph_, module_, record)};
            if (!record_fields_result) {
                return record_fields_result.error();
            }
            for (auto const path : (*std::move(record_fields_result))) {
                if ((records.packed[record] || path.storage.value) &&
                    !members.s7[path.member].flags.exclude()) {
                    auto const occurrence{graph_.resolved(path.module, members.type[path.member])};
                    if (members.count[path.member] ||
                        types.cpp_types.spelling(graph_.occurrences().cpp_type[occurrence]) !=
                            "bool") {
                        return diagnostics
                            .add<DiagnosticKind::packed_s7_member_must_be_a_single_boolean>(
                                {}, record_context, text(members.name[path.member]));
                    }
                }
            }
        }
        if (records.generate_member_names[record]) {
            auto const record_name{text(records.name[record]) +
                                   (records.constraint_policy[record] ? "Value" : "")};
            if (record_name == "member_names") {
                return diagnostics
                    .add<DiagnosticKind::generated_member_names_conflicts_with_record_name>(
                        {}, record_name);
            }
            auto const check_name = [&](StringId name) -> DiagnosticId {
                auto const value{text(name)};
                if (value == "member_names") {
                    return diagnostics
                        .add<DiagnosticKind::generated_member_names_conflicts_with_member_name>(
                            {}, value);
                }
                return {};
            };
            for (auto const id : declarations_.items(records.members[record])) {
                if (auto error{check_name(members.name[id])}; error.value) {
                    return error;
                }
            }
            for (auto const id : declarations_.items(records.functions[record])) {
                if (auto error{check_name(functions.name[id])}; error.value) {
                    return error;
                }
            }
        }
        if (records.constraint_policy[record]) {
            if (auto error{require_qualified_identifier(
                    diagnostics, *records.constraint_policy[record], "Record constraint policy")};
                error.value) {
                return error;
            }
        }
        struct AccessorKey {
            auto operator<=>(AccessorKey const&) const = default;

            schema::TypeId enumeration;
            std::string code;
        };

        std::vector<std::string> member_names;
        std::set<AccessorKey> accessor_keys;
        member_names.reserve(records.members[record].size());
        for (auto const member : declarations_.items(records.members[record])) {
            auto const ctx{
                std::format("{} member '{}'", record_context, text(members.name[member]))};
            if (auto error{require_identifier(diagnostics,
                                              text(members.name[member]),
                                              std::format("{} member name", record_context))};
                error.value) {
                return error;
            }

            member_names.push_back(text(members.name[member]));
            if (auto error{validate_type(diagnostics, members.type[member], ctx)}; error.value) {
                return error;
            }

            if (auto const key{members.enum_accessor[member]}) {
                auto enumeration_result{
                    graph_.find_reference(diagnostics, key->enumeration, module_)};
                if (!enumeration_result) {
                    return enumeration_result.error();
                }
                auto const enumeration{(*enumeration_result)};
                if (!enumeration || graph_.definition(*enumeration).kind() !=
                                        schema::TypeDefinitionKind::enumeration) {
                    return diagnostics.add<DiagnosticKind::enum_accessor_requires_a_declared_enum>(
                        {}, ctx);
                }
                auto const& domains{graph_.enum_domains()};
                auto const domain{domains.find(graph_.source_declaration(*enumeration))};
                auto const values{domains.values(domain)};
                auto const found{std::ranges::find_if(values, [&](auto value) {
                    return declarations_.enumerators.name[value] == key->enumerator;
                })};
                if (found == values.end()) {
                    return diagnostics.add<DiagnosticKind::unknown_accessor_enumerator>(
                        {}, ctx, text(key->enumerator));
                }
                auto const code{domains.code(domain, found - values.begin())};
                if (!accessor_keys
                         .emplace(*enumeration,
                                  code ? lispb::to_string(*code) : text(key->enumerator))
                         .second) {
                    return diagnostics.add<DiagnosticKind::duplicate_enum_accessor_key>(
                        {}, ctx, text(key->enumerator));
                }
            }
            if (records.packed[record] && (members.s7[member].minimum.kind != BoundKind::absent ||
                                           members.s7[member].maximum.kind != BoundKind::absent)) {
                return diagnostics
                    .add<DiagnosticKind::packed_member_bounds_belong_to_its_scalar_definition>({},
                                                                                               ctx);
            }
            if (members.relationship[member].has_value()) {
                if (auto error{validate_semantic_relation(
                        diagnostics, *members.relationship[member], ctx + " relationship")};
                    error.value) {
                    return error;
                }
            }
            if (members.count[member] == 0) {
                return diagnostics.add<DiagnosticKind::count_must_be_greater_than_zero>({}, ctx);
            }
        }
        if (auto error{
                require_unique_names(diagnostics, member_names, record_context + " members")};
            error.value) {
            return error;
        }

        if (auto error{validate_record_groups(diagnostics, record)}; error.value) {
            return error;
        }

        if (!accessor_keys.empty()) {
            for (auto const name : {"get", "set"}) {
                if (view(records.name[record]) == name ||
                    std::ranges::contains(member_names, name)) {
                    return diagnostics.add<DiagnosticKind::enum_accessor_conflicts_with>(
                        {}, record_context, name);
                }
            }
        }
        for (auto const member : declarations_.items(records.members[record])) {
            auto const initializer{members.initializer[member]};
            if (initializer.kind != InitializerKind::absent &&
                initializer.kind != InitializerKind::type_default) {
                if (auto error{validate_initializer(
                        diagnostics,
                        initializer,
                        members.type[member],
                        std::format("{} member {}", record_context, text(members.name[member])))};
                    error.value) {
                    return error;
                }
            }
            if (initializer.kind == InitializerKind::target &&
                view(declarations_.initializers.texts[initializer.index]).find_first_of(";\r\n#") !=
                    std::string::npos) {
                return diagnostics.add<
                    DiagnosticKind::record_initializer_must_be_a_brace_initializer_expression_list>(
                    {});
            }
        }
        std::set<std::string> signatures;
        for (auto const function : declarations_.items(records.functions[record])) {
            auto const function_name{text(functions.name[function])};
            auto const ctx{std::format("{} function '{}'", record_context, function_name)};
            if (function_name != "operator[]" && function_name != "operator+" &&
                function_name != "operator-" && function_name != "operator+=" &&
                function_name != "operator-=") {
                if (auto error{require_identifier(diagnostics, function_name, ctx)}; error.value) {
                    return error;
                }
            }
            if (function_name == text(records.name[record]) ||
                std::ranges::find(member_names, function_name) != member_names.end()) {
                return diagnostics.add<DiagnosticKind::collides_with_a_member_or_owning_type>({},
                                                                                              ctx);
            }
            if (auto error{validate_function(diagnostics, function, types, ctx, signatures)};
                error.value) {
                return error;
            }

            if (functions.definition_in_source[function] ||
                functions.template_parameters[function] || functions.requires_clause[function]) {
                return diagnostics.add<
                    DiagnosticKind::requires_an_ordinary_header_method_or_bodyless_declaration>(
                    {}, ctx);
            }
        }
        return {};
    }

    auto validate_tagged_union(Diagnostics& diagnostics, DeclarationHandle const owner)
        -> DiagnosticId {
        auto const& unions{declarations_.tagged_unions};
        auto const name{text(unions.name[owner])};
        if (auto error{require_identifier(diagnostics, name, "Tagged union name")}; error.value) {
            return error;
        }

        if (auto error{
                validate_export_specifier(diagnostics,
                                          unions.export_specifier[owner],
                                          std::format("Tagged union '{}' export specifier", name))};
            error.value) {
            return error;
        }

        auto const tag{unions.tag_enum[owner]};
        auto const& domains{graph_.enum_domains()};
        auto const domain{domains.find(tag)};
        auto const& children{declarations_.child_occurrences};
        std::set<StringId> case_names;
        for (auto const child : declarations_.items(unions.cases[owner])) {
            if (!case_names.insert(children.name[child]).second) {
                return diagnostics.add<DiagnosticKind::duplicate_tagged_union_case>(
                    {}, text(children.name[child]));
            }
            if (children.type[child].value != 0) {
                if (auto error{
                        validate_type(diagnostics,
                                      children.type[child],
                                      std::format("{} case {}", name, text(children.name[child])))};
                    error.value) {
                    return error;
                }

                if (unions.cpp_projection[owner]) {
                    if (auto error{
                            require_identifier(diagnostics,
                                               soa_namespace_name(text(children.name[child])),
                                               std::format("{} case accessor", name))};
                        error.value) {
                        return error;
                    }
                }
            }
        }

        auto const values{domains.values(domain)};
        std::set<std::uint64_t> codes;
        for (std::size_t ordinal{}; ordinal < values.size(); ++ordinal) {
            auto const value{values[ordinal]};
            auto const& enumerators{declarations_.enumerators};
            auto const code{domains.code(domain, ordinal)};
            if (!code || code->negative || !codes.insert(code->magnitude).second) {
                return diagnostics
                    .add<DiagnosticKind::tagged_union_needs_unique_nonnegative_numeric_tag_codes>(
                        {}, name);
            }
            auto const live{!enumerators.sentinel[value] && domains.count_value[domain] != value};
            if (live != case_names.contains(enumerators.name[value])) {
                return diagnostics
                    .add<DiagnosticKind::tagged_union_must_have_one_case_per_live_tag>(
                        {}, name, text(enumerators.name[value]));
            }
        }
        if (domains.signedness[domain] == schema::EnumSignedness::signed_) {
            return diagnostics.add<DiagnosticKind::tagged_union_requires_an_unsigned_tag>({}, name);
        }
        return {};
    }

    auto validate_integer_domain(Diagnostics& diagnostics,
                                 bool const signedness,
                                 PackedIntegerValue const minimum_value,
                                 PackedIntegerValue const maximum_value,
                                 std::optional<std::uint32_t> const bit_width,
                                 SchemaRange<PackedNamedCodeId> const named_codes,
                                 std::string const& ctx) -> DiagnosticId {
        if (maximum_value < minimum_value) {
            return diagnostics.add<DiagnosticKind::minimum_exceeds_maximum>({}, ctx);
        }
        if (!signedness && minimum_value.negative) {
            return diagnostics.add<DiagnosticKind::unsigned_domain_contains_a_negative_value>({},
                                                                                              ctx);
        }
        auto required_minimum{minimum_value};
        auto required_maximum{maximum_value};
        std::set<StringId> code_names;
        std::set<PackedIntegerValue> code_values;
        auto const& codes{declarations_.packed_named_codes};
        for (auto const code : declarations_.items(named_codes)) {
            auto const name{codes.name[code]};
            auto const value{codes.value[code]};
            auto const sentinel{codes.sentinel[code]};
            auto const code_context{std::format("{} code '{}'", ctx, text(name))};
            if (auto error{require_identifier(diagnostics, text(name), code_context + " name")};
                error.value) {
                return error;
            }

            if (!code_names.insert(name).second) {
                return diagnostics.add<DiagnosticKind::has_duplicate_code>({}, ctx, text(name));
            }
            if (!code_values.insert(value).second) {
                return diagnostics.add<DiagnosticKind::has_duplicate_code_value>({}, ctx, value);
            }
            if (!signedness && value.negative) {
                return diagnostics.add<DiagnosticKind::is_negative_in_an_unsigned_domain>(
                    {}, code_context);
            }
            auto const inside_live_range{minimum_value <= value && value <= maximum_value};
            if (sentinel == inside_live_range) {
                if (sentinel) {
                    return diagnostics.add<DiagnosticKind::sentinel_must_be_outside_the_live_range>(
                        {}, code_context);
                }
                return diagnostics.add<DiagnosticKind::non_sentinel_must_be_inside_the_live_range>(
                    {}, code_context);
            }
            if (value < required_minimum) {
                required_minimum = value;
            }
            if (required_maximum < value) {
                required_maximum = value;
            }
        }

        auto const minimum_bits{
            minimum_packed_integer_bits(required_minimum, required_maximum, signedness)};
        if (!minimum_bits.has_value()) {
            return diagnostics
                .add<DiagnosticKind::domain_does_not_fit_the_supported_1_64_bit_range>({}, ctx);
        }
        if (bit_width.has_value() && (*bit_width == 0 || *bit_width > 64)) {
            return diagnostics.add<DiagnosticKind::bit_width_must_be_in_the_range_1_64>({}, ctx);
        }
        if (bit_width.has_value() && *bit_width < *minimum_bits) {
            return diagnostics.add<DiagnosticKind::bit_width_is_smaller_than_the_required_bits>(
                {}, ctx, *bit_width, *minimum_bits);
        }
        return {};
    }

    auto validate_integer_scalar(Diagnostics& diagnostics, lispb::DeclarationHandle const& scalar)
        -> DiagnosticId {
        auto const& representations{declarations_.integer_scalars};
        auto const ctx{std::format("Integer scalar '{}'", text(representations.name[scalar]))};
        if (auto error{require_identifier(
                diagnostics, text(representations.name[scalar]), "Integer scalar name")};
            error.value) {
            return error;
        }

        if (representations.relationship[scalar].has_value()) {
            if (auto error{validate_semantic_relation(
                    diagnostics, *representations.relationship[scalar], ctx + " relationship")};
                error.value) {
                return error;
            }

            auto const relation_kind{
                declarations_.semantic_relations.kind[*representations.relationship[scalar]]};
            if (is_schema_relation_unsigned_index_relation(relation_kind) &&
                representations.signedness[scalar]) {
                return diagnostics
                    .add<DiagnosticKind::relationship_s_requires_an_unsigned_integer_scalar>(
                        {}, ctx, relation_kind);
            }
        }
        return {};
    }

    auto validate_soa(Diagnostics& diagnostics,
                      lispb::ModuleHandle const& module,
                      std::span<lispb::DeclarationHandle const> schemas,
                      TypeRegistry const& types) -> DiagnosticId {
        auto const& soas{declarations_.soas};
        auto const& members{declarations_.soa_members};
        auto const& functions{declarations_.functions};

        for (auto const& schema : schemas) {
            auto const schema_name{text(soas.name[schema])};
            if (auto error{require_identifier(diagnostics, schema_name, "SOA name")}; error.value) {
                return error;
            }

            auto const ctx{std::format("SOA '{}'", schema_name)};
            if (auto error{require_identifier(
                    diagnostics, soa_namespace_name(schema_name), ctx + " namespace")};
                error.value) {
                return error;
            }

            if (soas.field_mask_name[schema].has_value() !=
                soas.field_enum_name[schema].has_value()) {
                return diagnostics
                    .add<DiagnosticKind::soa_must_specify_both_field_mask_name_and_field_enum>(
                        {}, schema_name);
            }
            if (soas.field_mask_name[schema].has_value()) {
                if (auto error{require_identifier(diagnostics,
                                                  *soas.field_mask_name[schema],
                                                  std::format("SOA '{}' field mask", schema_name))};
                    error.value) {
                    return error;
                }

                if (auto error{require_identifier(diagnostics,
                                                  *soas.field_enum_name[schema],
                                                  std::format("SOA '{}' field enum", schema_name))};
                    error.value) {
                    return error;
                }
            }
            if (soas.members[schema].empty()) {
                return diagnostics.add<DiagnosticKind::table_must_have_columns>({}, schema_name);
            }
            std::vector<std::string> member_names;
            if (soas.equivalent_constructor[schema] && !soas.equivalent_type[schema]) {
                return diagnostics
                    .add<DiagnosticKind::soa_equivalent_constructor_requires_an_equivalent_type>(
                        {});
            }
            auto mapped_members{std::size_t{}};
            int mask_storage_member_count{};
            int mask_field_count{};
            for (auto const member : declarations_.items(soas.members[schema])) {
                auto const member_row{members.index(member)};
                if (members.equivalent_member[member_row]) {
                    ++mapped_members;
                    if (!soas.equivalent_type[schema]) {
                        return diagnostics
                            .add<DiagnosticKind::
                                     soa_equivalent_member_mapping_requires_an_equivalent_type>({});
                    }
                } else if (members.equivalent_accessor[member_row]) {
                    return diagnostics
                        .add<DiagnosticKind::soa_equivalent_accessor_requires_a_member_mapping>({});
                }
                auto const ctx{
                    std::format("Table '{}' column '{}'", schema_name, text(members.name[member]))};
                member_names.push_back(text(members.name[member]));
                if (auto error{
                        require_identifier(diagnostics,
                                           text(members.name[member]),
                                           std::format("Table '{}' column name", schema_name))};
                    error.value) {
                    return error;
                }

                if (auto error{reject_generated_name_collision(
                        diagnostics,
                        text(members.name[member]),
                        std::format("Table '{}' column name", schema_name),
                        true)};
                    error.value) {
                    return error;
                }

                if (auto error{validate_type(diagnostics, members.type[member], ctx)};
                    error.value) {
                    return error;
                }

                if (members.relationship[member].has_value()) {
                    if (auto error{validate_semantic_relation(
                            diagnostics, *members.relationship[member], ctx + " relationship")};
                        error.value) {
                        return error;
                    }
                }
                if (soas.field_mask_name[schema].has_value() &&
                    declarations_.type_refs.name[members.type[member]] ==
                        *soas.field_mask_name[schema]) {
                    ++mask_storage_member_count;
                    if (graph_.nested_table(graph_.resolved(module, members.type[member])).value) {
                        return diagnostics
                            .add<DiagnosticKind::soa_field_mask_storage_must_be_a_leaf_column>(
                                {}, schema_name);
                    }
                }
                if (!members.mask_dimensions[member].empty() && !members.mask_field[member]) {
                    return diagnostics
                        .add<DiagnosticKind::table_column_has_mask_dimensions_but_is_not_a_mask>(
                            {}, schema_name, text(members.name[member]));
                }
                if (members.mask_field[member]) {
                    ++mask_field_count;
                    if (!soas.field_mask_name[schema].has_value()) {
                        return diagnostics.add<
                            DiagnosticKind::table_column_is_a_mask_field_without_a_generated_field>(
                            {}, schema_name, text(members.name[member]));
                    }
                    if (graph_.nested_table(graph_.resolved(module, members.type[member])).value) {
                        return diagnostics
                            .add<DiagnosticKind::soa_mask_field_must_be_a_leaf_column>(
                                {}, schema_name, text(members.name[member]));
                    }
                    std::vector<StringId> dimension_names;
                    for (auto const dimension :
                         declarations_.items(members.mask_dimensions[member])) {
                        auto const index_name{
                            declarations_.soa_mask_dimensions.index_name[dimension]};
                        if (auto error{require_identifier(
                                diagnostics,
                                index_name,
                                std::format("SOA '{}' mask dimension index", schema_name))};
                            error.value) {
                            return error;
                        }

                        if (auto error{require_value(
                                diagnostics,
                                text(declarations_.soa_mask_dimensions.extent[dimension]),
                                std::format("SOA '{}' mask dimension extent", schema_name))};
                            error.value) {
                            return error;
                        }

                        if (std::ranges::contains(dimension_names, index_name)) {
                            return diagnostics
                                .add<DiagnosticKind::soa_mask_field_has_duplicate_dimension_names>(
                                    {}, schema_name, text(members.name[member]));
                        }
                        dimension_names.push_back(index_name);
                    }
                }
            }
            if (soas.field_mask_name[schema].has_value() && mask_storage_member_count != 1) {
                return diagnostics
                    .add<DiagnosticKind::soa_must_have_exactly_one_array_member_of_its_field>(
                        {}, schema_name);
            }
            if (soas.field_mask_name[schema].has_value() && mask_field_count == 0) {
                return diagnostics
                    .add<DiagnosticKind::soa_generated_field_mask_must_contain_at_least_one_field>(
                        {}, schema_name);
            }
            if (mapped_members != 0 && mapped_members != member_names.size()) {
                return diagnostics
                    .add<DiagnosticKind::soa_equivalent_member_mappings_must_cover_every_column>(
                        {});
            }
            if (auto error{require_unique_names(
                    diagnostics, member_names, std::format("Table '{}' columns", schema_name))};
                error.value) {
                return error;
            }

            if (auto error{validate_export_specifier(
                    diagnostics,
                    soas.export_specifier[schema],
                    std::format("SOA '{}' export specifier", schema_name))};
                error.value) {
                return error;
            }

            for (auto const declaration : declarations_.items(soas.using_declarations[schema])) {
                if (auto error{require_non_blank_value(
                        diagnostics,
                        declaration,
                        std::format("SOA '{}' using declaration", schema_name))};
                    error.value) {
                    return error;
                }
            }
            if (soas.equivalent_type[schema].has_value()) {
                if (auto error{validate_type(diagnostics,
                                             *soas.equivalent_type[schema],
                                             std::format("SOA '{}' equivalent", schema_name))};
                    error.value) {
                    return error;
                }
            }
            auto validate_functions = [&](SchemaRange<FunctionSchemaId> function_ids,
                                          std::set<std::string>& function_signatures,
                                          bool const read_only,
                                          bool const owner = false) -> DiagnosticId {
                for (auto const function : declarations_.items(function_ids)) {
                    auto const ctx{std::format(
                        "SOA '{}' function '{}'", schema_name, text(functions.name[function]))};
                    if (auto error{validate_function(
                            diagnostics, function, types, ctx, function_signatures, owner)};
                        error.value) {
                        return error;
                    }

                    if (auto const columns{functions.append_columns[function]}) {
                        auto const declared{declarations_.items(soas.members[schema])};
                        for (auto const column : declarations_.items(*columns)) {
                            auto const found{std::ranges::find(declared, column, [&](auto member) {
                                return members.name[member];
                            })};
                            if (found == declared.end() ||
                                graph_.nested_table(graph_.resolved(module, members.type[*found]))
                                    .value) {
                                return diagnostics.add<
                                    DiagnosticKind::append_column_must_name_a_direct_array_member>(
                                    {}, ctx, text(column));
                            }
                        }
                    }
                    if (read_only && !functions.is_const[function] &&
                        !functions.is_static[function]) {
                        return diagnostics
                            .add<DiagnosticKind::read_only_view_functions_must_be_const>({}, ctx);
                    }
                    if (functions.definition_in_source[function] &&
                        !declarations_.module_settings_store
                             .source[declarations_.normal_modules.settings[module]]) {
                        return diagnostics
                            .add<DiagnosticKind::out_of_line_function_requires_a_source_output>(
                                {}, ctx);
                    }
                    if (functions.is_static[function] &&
                        std::ranges::any_of(declarations_.items(functions.body_lines[function]),
                                            [&](auto const line) {
                                                return view(line).find("$column(") !=
                                                       std::string::npos;
                                            })) {
                        return diagnostics
                            .add<DiagnosticKind::static_function_cannot_access_a_receiver_column>(
                                {}, ctx);
                    }
                    for (auto const body : declarations_.items(functions.body_lines[function])) {
                        if (auto error{cpp::detail::validate_soa_body_columns(
                                diagnostics, graph_, module, schema, view(body))};
                            error.value) {
                            return error;
                        }
                    }
                    if (auto error{
                            require_identifier(diagnostics,
                                               text(functions.name[function]),
                                               std::format("SOA '{}' function name", schema_name))};
                        error.value) {
                        return error;
                    }

                    if (text(functions.name[function]) == schema_name) {
                        return diagnostics.add<DiagnosticKind::collides_with_its_owning_type>({},
                                                                                              ctx);
                    }
                    if (auto error{reject_generated_name_collision(
                            diagnostics, text(functions.name[function]), ctx, false)};
                        error.value) {
                        return error;
                    }
                }
                return {};
            };
            std::set<std::string> owner_signatures;
            std::set<std::string> view_signatures;
            if (auto error{
                    validate_functions(soas.functions[schema], owner_signatures, false, true)};
                error.value) {
                return error;
            }

            if (auto error{
                    validate_functions(soas.const_view_functions[schema], view_signatures, true)};
                error.value) {
                return error;
            }

            if (auto error{validate_functions(
                    soas.mutable_view_functions[schema], view_signatures, false)};
                error.value) {
                return error;
            }
        }
        for (auto const& root : schemas) {
            std::set<std::string> flattened_names;
            auto visit = [&](auto&& self,
                             lispb::DeclarationHandle schema,
                             lispb::ModuleHandle current_module,
                             std::string const& prefix) -> DiagnosticId {
                for (auto const member : declarations_.items(soas.members[schema])) {
                    auto const flattened{
                        prefix.empty() ? text(members.name[member])
                                       : std::format("{}_{}", prefix, text(members.name[member]))};
                    if (flattened == "column_count" || flattened.contains("__") ||
                        flattened.back() == '_') {
                        return diagnostics
                            .add<DiagnosticKind::
                                     single_allocation_leaf_would_generate_reserved_identifiers>(
                                {}, flattened);
                    }
                    auto const child{
                        graph_.nested_table(graph_.resolved(current_module, members.type[member]))};
                    if (text(members.name[member]) == "validate" ||
                        text(members.name[member]) == "capacity_blocks") {
                        return diagnostics
                            .add<DiagnosticKind::member_collides_with_compact_view_api>(
                                {}, text(members.name[member]));
                    }
                    if (!child.value) {
                        if (!flattened_names.insert(flattened).second) {
                            return diagnostics.add<
                                DiagnosticKind::single_allocation_flattened_leaf_name_collision>(
                                {}, flattened);
                        }
                        continue;
                    }
                    if (auto error{self(self, child, graph_.declaration_module(child), flattened)};
                        error.value) {
                        return error;
                    }
                }
                return {};
            };
            if (auto error{visit(visit, root, module, {})}; error.value) {
                return error;
            }
        }
        return {};
    }

    auto validate_facade(Diagnostics& diagnostics,
                         lispb::DeclarationHandle const& facade,
                         lispb::ModuleSettingsId const& settings,
                         TypeRegistry const& types) -> DiagnosticId {
        auto const& facades{declarations_.facades};
        auto const& methods{declarations_.facade_methods};
        auto const facade_context{std::format("Facade '{}'", text(facades.name[facade]))};

        if (auto error{require_identifier(diagnostics, text(facades.name[facade]), "Facade name")};
            error.value) {
            return error;
        }

        if (auto error{require_identifier(diagnostics,
                                          text(facades.target_member_name[facade]),
                                          std::format("{} target member", facade_context))};
            error.value) {
            return error;
        }

        if (auto error{validate_type(
                diagnostics, facades.target_type[facade], facade_context + " target")};
            error.value) {
            return error;
        }

        if (facades.methods[facade].empty()) {
            return diagnostics.add<DiagnosticKind::must_have_methods>({}, facade_context);
        }
        if (facades.definitions_in_source[facade] &&
            !declarations_.module_settings_store.source[settings].has_value()) {
            return diagnostics.add<DiagnosticKind::definitions_in_source_require_a_source_output>(
                {}, facade_context);
        }

        if (auto error{require_unique_names(
                diagnostics, facades.friends[facade], facade_context + " friends")};
            error.value) {
            return error;
        }

        for (auto const friend_name : declarations_.items(facades.friends[facade])) {
            auto name{view(friend_name)};
            if (name.starts_with("::")) {
                name.remove_prefix(2);
            }
            if (auto error{
                    require_qualified_identifier(diagnostics, name, facade_context + " friend")};
                error.value) {
                return error;
            }
        }
        if (auto error{
                validate_export_specifier(diagnostics,
                                          facades.export_specifier[facade],
                                          std::format("{} export specifier", facade_context))};
            error.value) {
            return error;
        }

        if (facades.reference_target[facade] && !facades.validation_lines[facade].empty()) {
            return diagnostics.add<DiagnosticKind::reference_targets_cannot_have_target_validation>(
                {}, facade_context);
        }
        if (text(facades.target_member_name[facade]) == "bind") {
            return diagnostics.add<DiagnosticKind::target_member_collides_with_bind>(
                {}, facade_context);
        }
        for (auto const dependency : declarations_.items(facades.validation_dependencies[facade])) {
            if (auto error{validate_dependency(diagnostics, dependency, types, facade_context)};
                error.value) {
                return error;
            }
        }
        std::set<std::string> method_signatures;
        if (!facades.reference_target[facade]) {
            method_signatures.insert(signature(
                strings_.intern("bind"),
                {std::string{types.cpp_types.spelling(resolved_type(facades.target_type[facade]))} +
                 "&"},
                false));
        }
        for (auto const method : declarations_.items(facades.methods[facade])) {
            if (auto error{require_identifier(diagnostics,
                                              text(methods.name[method]),
                                              std::format("{} method name", facade_context))};
                error.value) {
                return error;
            }

            if (text(methods.name[method]) == text(facades.target_member_name[facade]) ||
                text(methods.name[method]) == text(facades.name[facade])) {
                return diagnostics.add<DiagnosticKind::method_collides_with_a_generated_member>(
                    {}, facade_context, text(methods.name[method]));
            }
            if (methods.target_name[method].has_value()) {
                for (auto const component :
                     view(*methods.target_name[method]) | std::views::split('.')) {
                    if (auto error{require_identifier(
                            diagnostics,
                            std::string_view{component.begin(), component.end()},
                            std::format("{} method target name", facade_context))};
                        error.value) {
                        return error;
                    }
                }
                if (auto error{require_value(diagnostics,
                                             *methods.target_name[method],
                                             std::format("{} method target name", facade_context))};
                    error.value) {
                    return error;
                }
            }
            if (auto error{validate_type(diagnostics,
                                         methods.return_type[method],
                                         std::format("{} method '{}' return",
                                                     facade_context,
                                                     text(methods.name[method])))};
                error.value) {
                return error;
            }

            auto const ctx{
                std::format("{} method '{}'", facade_context, text(methods.name[method]))};
            auto parameter_types_result{
                parameter_type_names(diagnostics, methods.parameters[method], types, ctx)};
            if (!parameter_types_result) {
                return parameter_types_result.error();
            }
            auto const parameter_types{(*std::move(parameter_types_result))};
            auto const method_signature{
                signature(methods.name[method], parameter_types, methods.is_const[method])};
            if (!method_signatures.insert(method_signature).second) {
                return diagnostics.add<DiagnosticKind::duplicate_signature>({}, ctx);
            }
        }
        return {};
    }

    auto validate_settings_module(Diagnostics& diagnostics,
                                  lispb::ModuleHandle const& module,
                                  TypeRegistry const& types) -> DiagnosticId {
        auto const& modules{declarations_.settings_modules};
        auto const& settings{declarations_.settings};
        auto const& controls{declarations_.setting_controls};
        auto const& categories{declarations_.setting_categories};

        auto const ctx{
            std::format("Settings module '{}'",
                        text(declarations_.module_settings_store.name[modules.settings[module]]))};
        if (!declarations_.module_settings_store.source[modules.settings[module]].has_value()) {
            return diagnostics.add<DiagnosticKind::must_have_a_source_output>({}, ctx);
        }
        if (auto error{require_identifier(
                diagnostics, text(modules.state_name[module]), std::format("{} state name", ctx))};
            error.value) {
            return error;
        }

        if (auto error{validate_export_specifier(diagnostics,
                                                 modules.export_specifier[module],
                                                 std::format("{} export specifier", ctx))};
            error.value) {
            return error;
        }

        if (modules.categories[module].empty()) {
            return diagnostics.add<DiagnosticKind::must_have_categories>({}, ctx);
        }
        if (modules.settings_list[module].empty()) {
            return diagnostics.add<DiagnosticKind::must_have_settings>({}, ctx);
        }

        std::set<std::string> category_names;
        for (auto const category : declarations_.items(modules.categories[module])) {
            if (auto error{require_identifier(diagnostics,
                                              text(categories.name[category]),
                                              std::format("{} category name", ctx))};
                error.value) {
                return error;
            }

            if (auto error{require_value(diagnostics,
                                         text(categories.label[category]),
                                         std::format("{} category label", ctx))};
                error.value) {
                return error;
            }

            if (!category_names.insert(text(categories.name[category])).second) {
                return diagnostics.add<DiagnosticKind::has_duplicate_category>(
                    {}, ctx, text(categories.name[category]));
            }
        }

        std::set<std::string> setting_names;
        for (auto const setting : declarations_.items(modules.settings_list[module])) {
            auto const control{settings.control[setting]};
            auto const setting_context{
                std::format("{} setting '{}'", ctx, text(settings.name[setting]))};
            if (auto error{require_identifier(
                    diagnostics, text(settings.name[setting]), setting_context + " name")};
                error.value) {
                return error;
            }

            if (!setting_names.insert(text(settings.name[setting])).second) {
                return diagnostics.add<DiagnosticKind::has_duplicate_setting>(
                    {}, ctx, text(settings.name[setting]));
            }
            if (auto error{require_value(
                    diagnostics, text(settings.label[setting]), setting_context + " label")};
                error.value) {
                return error;
            }

            if (settings.tooltip[setting].has_value()) {
                if (auto error{require_value(
                        diagnostics, *settings.tooltip[setting], setting_context + " tooltip")};
                    error.value) {
                    return error;
                }
            }
            if (!category_names.contains(text(settings.category[setting]))) {
                return diagnostics.add<DiagnosticKind::has_unknown_category>(
                    {}, setting_context, text(settings.category[setting]));
            }
            if (auto error{validate_type(
                    diagnostics, settings.value_type[setting], setting_context + " value")};
                error.value) {
                return error;
            }

            if (controls.options_provider[control].has_value()) {
                if (auto error{
                        require_identifier(diagnostics,
                                           *controls.options_provider[control],
                                           std::format("{} options provider", setting_context))};
                    error.value) {
                    return error;
                }
            }
            if (controls.availability_provider[control].has_value()) {
                if (auto error{require_identifier(
                        diagnostics,
                        *controls.availability_provider[control],
                        std::format("{} availability provider", setting_context))};
                    error.value) {
                    return error;
                }
            }

            auto const has_range{controls.minimum[control].has_value() ||
                                 controls.maximum[control].has_value() ||
                                 controls.step[control].has_value()};
            if (is_schema_setting_control_range(controls.kind[control])) {
                if (!controls.minimum[control].has_value() ||
                    !controls.maximum[control].has_value() || !controls.step[control].has_value()) {
                    return diagnostics.add<DiagnosticKind::range_requires_min_max_and_step>(
                        {}, setting_context);
                }
                if (*controls.minimum[control] >= *controls.maximum[control] ||
                    *controls.step[control] <= 0.0) {
                    return diagnostics.add<DiagnosticKind::has_an_invalid_range>({},
                                                                                 setting_context);
                }
            } else if (has_range) {
                return diagnostics.add<DiagnosticKind::non_range_control_has_range_values>(
                    {}, setting_context);
            }
            if (controls.kind[control] == lispb::LanguageKeyword::choice &&
                !controls.options_provider[control].has_value()) {
                return diagnostics.add<DiagnosticKind::choice_requires_an_options_provider>(
                    {}, setting_context);
            }
            if (controls.kind[control] == lispb::LanguageKeyword::custom) {
                if (!controls.custom_row[control].has_value()) {
                    return diagnostics.add<DiagnosticKind::custom_control_requires_custom_row>(
                        {}, setting_context);
                }
                if (auto error{require_identifier(diagnostics,
                                                  *controls.custom_row[control],
                                                  std::format("{} custom row", setting_context))};
                    error.value) {
                    return error;
                }

            } else if (controls.custom_row[control].has_value()) {
                return diagnostics.add<DiagnosticKind::non_custom_control_has_custom_row>(
                    {}, setting_context);
            }
            auto const type{
                std::string{types.cpp_types.spelling(resolved_type(settings.value_type[setting]))}};
            if (controls.kind[control] == lispb::LanguageKeyword::toggle && type != "bool") {
                return diagnostics.add<DiagnosticKind::toggle_value_type_must_be_bool>(
                    {}, setting_context);
            }
            if (controls.kind[control] == lispb::LanguageKeyword::float_range && type != "float") {
                return diagnostics.add<DiagnosticKind::float_range_value_type_must_be_float>(
                    {}, setting_context);
            }
            if (controls.kind[control] == lispb::LanguageKeyword::integer_range &&
                type != "std::int32_t") {
                return diagnostics
                    .add<DiagnosticKind::integer_range_value_type_must_be_std_int32_t>(
                        {}, setting_context);
            }
        }
        return {};
    }

    auto validate_normal_module(Diagnostics& diagnostics,
                                lispb::ModuleHandle const& module,
                                Manifest const& manifest,
                                std::map<std::string, DeclarationHandle>& generated_names)
        -> DiagnosticId {
        auto const& modules{declarations_.normal_modules};
        auto const& settings{declarations_.module_settings_store};

        std::vector<lispb::DeclarationHandle> schemas;
        std::set<lispb::StringId> names;
        std::set<lispb::StringId> local_generated_names;
        auto const settings_row{settings.index(modules.settings[modules.index(module)])};
        auto const namespace_name{settings.namespace_name[settings_row]};
        auto const prefix{namespace_name ? text(*namespace_name) + "::" : std::string{}};
        for (auto const declaration : declarations_.expanded_declarations(module)) {
            auto const name{declaration_name(declarations_, declaration)};
            if (!names.insert(name).second) {
                return diagnostics.add<DiagnosticKind::duplicate_declaration_name_in_module>(
                    {}, text(settings.name[modules.settings[module]]), text(name));
            }
            for (auto const generated_name : generated_cpp_names(declarations_, declaration)) {
                auto const relative_name{text(generated_name)};
                auto const qualified_name{prefix + relative_name};
                auto const helper{declaration.kind() != LanguageKeyword::table &&
                                  relative_name.starts_with("detail::")};
                auto namespace_collision{packed_helper_namespaces_.contains(qualified_name) &&
                                         declaration.kind() != LanguageKeyword::table};
                if (helper) {
                    auto const scope{prefix + "detail"};
                    auto const existing_scope{generated_names.find(scope)};
                    namespace_collision = namespace_collision ||
                                          (existing_scope != generated_names.end() &&
                                           existing_scope->second.kind() != LanguageKeyword::table);
                    packed_helper_namespaces_.insert(scope);
                    packed_helper_names_.insert(qualified_name);
                }
                auto const [existing,
                            inserted]{generated_names.emplace(qualified_name, declaration)};
                // Preserve ordinary cross-module ambiguity handling while reserving SoA scopes.
                auto const soa_collision{!inserted &&
                                         (declaration.kind() == LanguageKeyword::table ||
                                          existing->second.kind() == LanguageKeyword::table)};
                auto const helper_collision{
                    !inserted && packed_helper_names_.contains(qualified_name) &&
                    declaration_name(declarations_, existing->second) != name};
                if (!local_generated_names.insert(generated_name).second || soa_collision ||
                    helper_collision || namespace_collision) {
                    return diagnostics.add<DiagnosticKind::generated_cpp_name_collision_in_module>(
                        {}, text(settings.name[modules.settings[module]]), text(generated_name));
                }
            }
            {
                auto const value{declaration};
                switch (value.kind()) {
                    case LanguageKeyword::enum_array:
                        if (auto error{validate_enum_array(diagnostics, value)}; error.value) {
                            return error;
                        }

                        break;
                    case LanguageKeyword::enum_: {

                        if (auto error{validate_enum(diagnostics, value)}; error.value) {
                            return error;
                        }

                        break;
                    }
                    case LanguageKeyword::record: {

                        if (auto error{validate_record(diagnostics, value, manifest.types)};
                            error.value) {
                            return error;
                        }

                        break;
                    }
                    case LanguageKeyword::tagged_union:
                        if (auto error{validate_tagged_union(diagnostics, value)}; error.value) {
                            return error;
                        }

                        break;
                    case LanguageKeyword::integer_scalar: {

                        if (auto error{validate_integer_scalar(diagnostics, value)}; error.value) {
                            return error;
                        }

                        break;
                    }
                    case LanguageKeyword::facade: {

                        if (auto error{validate_facade(
                                diagnostics, value, modules.settings[module], manifest.types)};
                            error.value) {
                            return error;
                        }

                        break;
                    }
                    case LanguageKeyword::table: {

                        schemas.push_back(value);
                        break;
                    }
                    default:
                        std::unreachable();
                }
            }
        }
        if (!schemas.empty()) {
            if (auto error{validate_soa(diagnostics, module, schemas, manifest.types)};
                error.value) {
                return error;
            }
        }
        return {};
    }

    auto run_integer_domains(Diagnostics& diagnostics) -> DiagnosticId {
        auto const& registered{manifest_.types.registered};
        std::set<ExternalScalarId> checked;
        for (auto const& [name, type] : manifest_.types.entries) {
            auto const scalar{registered.semantics[registered.index(type)]};
            if (scalar.kind() != ExternalScalarKind::integer || !checked.insert(scalar).second) {
                continue;
            }
            auto const row{registered.integer_index(scalar)};
            if (auto error{
                    validate_integer_domain(diagnostics,
                                            registered.integer_signedness[row] != 0,
                                            registered.integer_minimums[row],
                                            registered.integer_maximums[row],
                                            registered.integer_widths[row],
                                            registered.integer_codes[row],
                                            std::format("External integer '{}'", text(name)))};
                error.value) {
                return error;
            }
        }
        auto const& scalars{declarations_.integer_scalars};
        for (auto const module : manifest_.modules) {
            if (module.kind() != LanguageKeyword::schema_module) {
                continue;
            }
            auto const decls{
                declarations_.items(declarations_.normal_modules.declarations[module])};
            for (auto const declaration : decls) {
                if (declaration.kind() != LanguageKeyword::integer_scalar) {
                    continue;
                }
                auto const row{scalars.index(declaration)};
                if (auto error{validate_integer_domain(
                        diagnostics,
                        scalars.signedness[row] != 0,
                        scalars.minimum_value[row],
                        scalars.maximum_value[row],
                        scalars.bit_width[row],
                        scalars.named_codes[row],
                        std::format("Integer scalar '{}'", text(scalars.name[row])))};
                    error.value) {
                    return error;
                }
            }
        }
        return {};
    }

    auto run(Diagnostics& diagnostics, Manifest const& manifest) -> DiagnosticId {
        auto const& settings{declarations_.module_settings_store};
        auto const& modules{declarations_.normal_modules};
        auto const& settings_modules{declarations_.settings_modules};

        if (manifest.schema_version != manifest_schema_version) {
            return diagnostics.add<DiagnosticKind::unsupported_manifest_schema_version_expected>(
                {}, manifest.schema_version, manifest_schema_version);
        }
        std::set<lispb::StringId> module_names;
        std::set<std::string> output_paths;
        std::map<std::string, DeclarationHandle> generated_names;
        auto const& cpp_types{manifest.types.cpp_types};
        for (auto const& [name_id, registered] : manifest.types.entries) {
            auto const name{std::string{cpp_types.strings().view(name_id)}};
            auto const type{
                manifest.types.registered.cpp_type[manifest.types.registered.index(registered)]};
            auto const type_spelling{std::string{cpp_types.spelling(type)}};
            auto external_scalar_schema_result{
                external_scalar_schema(diagnostics, manifest.types, type_spelling)};
            if (!external_scalar_schema_result) {
                return external_scalar_schema_result.error();
            }

            if (auto error{require_value(diagnostics, name, "Type name")}; error.value) {
                return error;
            }

            if (auto error{require_value(
                    diagnostics, type_spelling, std::format("Type '{}' spelling", name))};
                error.value) {
                return error;
            }

            for (auto const dependency : cpp_types.dependencies(type)) {
                if (auto error{validate_type_dependency(diagnostics,
                                                        cpp_types,
                                                        dependency,
                                                        std::format("Type '{}' dependency", name))};
                    error.value) {
                    return error;
                }
            }
        }
        for (auto const schema : manifest.modules) {
            module_ = schema;
            {
                auto const module{schema};
                switch (module.kind()) {
                    case LanguageKeyword::schema_module: {
                        auto const settings_id{modules.settings[module]};
                        if (auto error{validate_settings(diagnostics, settings_id)}; error.value) {
                            return error;
                        }

                        if (!module_names.insert(settings.name[settings_id]).second) {
                            return diagnostics.add<DiagnosticKind::duplicate_module_name>(
                                {}, text(settings.name[settings_id]));
                        }
                        for (auto const& path : {std::optional{settings.header[settings_id]},
                                                 settings.source[settings_id]}) {
                            if (path.has_value() && path->value != 0 &&
                                !output_paths
                                     .insert(output_path_key(std::filesystem::path{text(*path)}))
                                     .second) {
                                return diagnostics
                                    .add<DiagnosticKind::duplicate_generated_output_path>(
                                        {}, text(*path));
                            }
                        }

                        if (auto error{validate_normal_module(
                                diagnostics, module, manifest, generated_names)};
                            error.value) {
                            return error;
                        }

                        break;
                    }
                    case LanguageKeyword::settings_module: {
                        auto const settings_id{settings_modules.settings[module]};
                        if (auto error{validate_settings(diagnostics, settings_id)}; error.value) {
                            return error;
                        }

                        if (!module_names.insert(settings.name[settings_id]).second) {
                            return diagnostics.add<DiagnosticKind::duplicate_module_name>(
                                {}, text(settings.name[settings_id]));
                        }
                        for (auto const& path : {std::optional{settings.header[settings_id]},
                                                 settings.source[settings_id]}) {
                            if (path.has_value() && path->value != 0 &&
                                !output_paths
                                     .insert(output_path_key(std::filesystem::path{text(*path)}))
                                     .second) {
                                return diagnostics
                                    .add<DiagnosticKind::duplicate_generated_output_path>(
                                        {}, text(*path));
                            }
                        }

                        if (auto error{
                                validate_settings_module(diagnostics, module, manifest.types)};
                            error.value) {
                            return error;
                        }

                        break;
                    }
                    default:
                        std::unreachable();
                }
            }
        }
        return {};
    }
  private:
    Manifest const& manifest_;
    lispb::schema::TypeGraph const& graph_;
    Declarations& declarations_;
    lispb::Strings& strings_;
    ModuleHandle module_;
    std::set<std::string> packed_helper_names_;
    std::set<std::string> packed_helper_namespaces_;
};

} // namespace

auto validate_integer_domains(Diagnostics& diagnostics,
                              Manifest const& manifest,
                              lispb::schema::TypeGraph const& graph) -> DiagnosticId {
    if (auto error{Validator{manifest, graph}.run_integer_domains(diagnostics)}; error.value) {
        return error;
    }

    return {};
}

auto validate_manifest(Diagnostics& diagnostics,
                       Manifest const& manifest,
                       lispb::schema::TypeGraph const& graph) -> DiagnosticId {
    if (auto error{Validator{manifest, graph}.run(diagnostics, manifest)}; error.value) {
        return error;
    }

    return {};
}

} // namespace lispb::cpp::detail
