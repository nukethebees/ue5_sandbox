#include "validation.h"

#include "soa_body.h"
#include <ioj/enum_traits.h>

#include <lispb/cpp/cpp_types.h>
#include <lispb/cpp/identifiers.h>
#include <lispb/cpp/indices.h>
#include <lispb/diagnostics.h>
#include <lispb/error_or.h>
#include <lispb/fixed_width_integer_types.h>
#include <lispb/identifier_spelling.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/path_utils.h>
#include <lispb/schema/bit_width.h>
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
#include <lispb/schema/soa_types.h>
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
    schema::SoaBodies bodies;
    Validator(Diagnostics& diagnostics,
              Manifest const& manifest,
              lispb::schema::TypeGraph const& graph)
        : diagnostics_{diagnostics}
        , manifest_{manifest}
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
    auto require_value(lispb::StringId id, std::string const& ctx) -> DiagnosticId {
        return require_value(view(id), ctx);
    }
    auto require_non_blank_value(lispb::StringId id, std::string const& ctx) -> DiagnosticId {
        return require_non_blank_value(view(id), ctx);
    }
    auto require_identifier(lispb::StringId id, std::string const& ctx) -> DiagnosticId {
        return require_identifier(view(id), ctx);
    }
    auto require_qualified_identifier(lispb::StringId id, std::string const& ctx) -> DiagnosticId {
        return require_qualified_identifier(view(id), ctx);
    }
    auto require_unique_names(SchemaRange<StringId> names, std::string const& ctx) -> DiagnosticId {
        std::vector<std::string_view> spellings;
        spellings.reserve(names.size());
        for (auto const name : declarations_.items(names)) {
            spellings.push_back(view(name));
        }
        return require_unique_names(std::move(spellings), ctx);
    }
    auto require_value(std::string_view value, std::string const& ctx) -> DiagnosticId {
        if (value.empty()) {
            return diagnostics_.add<DiagnosticKind::must_not_be_empty>({}, ctx);
        }
        return {};
    }

    auto require_non_blank_value(std::string_view value, std::string const& ctx) -> DiagnosticId {
        using Result = DiagnosticId;

        RETURN_IF_ERROR(require_value(value, ctx));

        if (value.find_first_not_of(" \t\r\n") == std::string_view::npos) {
            return diagnostics_.add<DiagnosticKind::must_not_be_blank>({}, ctx);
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

    auto reject_generated_name_collision(std::string_view const value,
                                         std::string const& ctx,
                                         bool const include_mutations) -> DiagnosticId {
        if (is_generated_storage_member_name(value) ||
            (include_mutations && is_generated_mutation_name(value))) {
            return diagnostics_.add<DiagnosticKind::collides_with_generated_api>({}, ctx, value);
        }
        return {};
    }

    auto require_identifier(std::string_view value, std::string const& ctx) -> DiagnosticId {
        using Result = DiagnosticId;

        RETURN_IF_ERROR(require_value(value, ctx));

        if (!is_identifier_spelling(value)) {
            return diagnostics_.add<DiagnosticKind::must_be_a_cpp_identifier>({}, ctx, value);
        }
        if (is_reserved_identifier(value)) {
            return diagnostics_.add<DiagnosticKind::must_not_be_a_reserved_cpp_identifier>(
                {}, ctx, value);
        }
        return {};
    }

    auto require_qualified_identifier(std::string_view value, std::string const& ctx)
        -> DiagnosticId {
        using Result = DiagnosticId;

        RETURN_IF_ERROR(require_value(value, ctx));

        if (!is_qualified_identifier_spelling(value, [](std::string_view part) noexcept {
                return is_identifier_spelling(part) && !is_reserved_identifier(part);
            })) {
            return diagnostics_.add<DiagnosticKind::must_be_a_qualified_cpp_identifier>(
                {}, ctx, value);
        }
        return {};
    }

    auto require_unique_names(std::vector<std::string> const& names, std::string const& ctx)
        -> DiagnosticId {
        return require_unique_names(std::vector<std::string_view>{names.begin(), names.end()}, ctx);
    }

    auto require_unique_names(std::vector<std::string_view> names, std::string const& ctx)
        -> DiagnosticId {
        using Result = DiagnosticId;

        if (names.empty()) {
            return {};
        }
        std::ranges::sort(names);
        RETURN_IF_ERROR(require_value(names.front(), ctx));

        if (auto const duplicate{std::ranges::adjacent_find(names)}; duplicate != names.end()) {
            return diagnostics_.add<DiagnosticKind::contains_duplicate_name>({}, ctx, *duplicate);
        }
        return {};
    }

    auto validate_type(TypeRefId reference, std::string const& ctx) -> DiagnosticId {
        using Result = DiagnosticId;

        auto const type{reference};
        RETURN_IF_ERROR(require_value(text(declarations_.type_refs.name[type]), ctx + " type"));

        if (declarations_.type_refs.nested[type].has_value()) {
            RETURN_IF_ERROR(require_value(*declarations_.type_refs.nested[type],
                                          std::format("{} nested type", ctx)));
        }
        static_cast<void>(graph_.resolved(module_, reference));
        return {};
    }

    auto validate_semantic_relation(lispb::SemanticRelationId const& relationship,
                                    std::string const& ctx) -> DiagnosticId {
        using Result = DiagnosticId;

        RETURN_IF_ERROR(validate_type(declarations_.semantic_relations.target[relationship], ctx));

        auto const offset_relation{declarations_.semantic_relations.kind[relationship] ==
                                   lispb::LanguageKeyword::offset_into};
        if (offset_relation != declarations_.semantic_relations.unit[relationship].has_value()) {
            if (offset_relation) {
                return diagnostics_.add<DiagnosticKind::offset_into_requires_an_explicit_unit>({},
                                                                                               ctx);
            }
            return diagnostics_.add<DiagnosticKind::unit_is_only_valid_for_offset_into>({}, ctx);
        }
        return {};
    }

    auto validate_type_dependency(cpp::CppTypes const& types,
                                  cpp::TypeDependencyId const dependency,
                                  std::string const& ctx) -> DiagnosticId {
        using Result = DiagnosticId;

        RETURN_IF_ERROR(
            require_value(std::string{types.dependency_spelling(dependency)}, ctx + " spelling"));

        if (auto const header{types.dependency_header(dependency)}) {
            RETURN_IF_ERROR(require_value(std::string{*header}, ctx + " header"));
        }
        return {};
    }

    auto validate_export_specifier(lispb::StringId const value, std::string const& ctx)
        -> DiagnosticId {
        using Result = DiagnosticId;

        if (value.value != 0) {
            RETURN_IF_ERROR(require_identifier(value, ctx));
        }
        return {};
    }

    auto validate_dependency(lispb::StringId key, TypeRegistry const& types, std::string const& ctx)
        -> DiagnosticId {
        using Result = DiagnosticId;

        RETURN_IF_ERROR(require_non_blank_value(key, ctx + " dependency"));

        auto const found{types.find(view(key))};
        if (!found ||
            types.cpp_types.dependencies(types.registered.cpp_type[types.registered.index(*found)])
                .empty()) {
            return diagnostics_.add<DiagnosticKind::has_unknown_dependency>({}, ctx, text(key));
        }
        return {};
    }

    auto parameter_type_names(SchemaRange<ParameterId> parameters,
                              TypeRegistry const& types,
                              std::string const& ctx,
                              bool emit_cpp = true) -> ErrorOr<std::vector<std::string>> {
        using Result = ErrorOr<std::vector<std::string>>;

        auto const& parameter_schemas{declarations_.parameters};
        std::vector<std::string> names;
        std::vector<std::string> type_names;
        bool has_default{};
        for (auto const parameter : declarations_.items(parameters)) {
            auto const name{text(parameter_schemas.name[parameter])};
            names.push_back(name);
            RETURN_IF_ERROR(require_identifier(name, std::format("{} parameter name", ctx)));

            RETURN_IF_ERROR(validate_type(parameter_schemas.type[parameter],
                                          std::format("{} parameter '{}'", ctx, name)));

            type_names.push_back(std::string{
                types.cpp_types.spelling(resolved_type(parameter_schemas.type[parameter]))});
            if (parameter_schemas.default_value[parameter].has_value()) {
                auto const initializer{*parameter_schemas.default_value[parameter]};
                RETURN_IF_ERROR(validate_initializer(initializer,
                                                     parameter_schemas.type[parameter],
                                                     std::format("{} parameter {}", ctx, name),
                                                     emit_cpp));

                if (initializer.kind == InitializerKind::target) {
                    RETURN_IF_ERROR(require_non_blank_value(
                        declarations_.initializers.texts[initializer.index],
                        std::format("{} parameter '{}' default", ctx, name)));
                }
                has_default = true;
            } else if (has_default) {
                return err<Result>(
                    diagnostics_
                        .add<DiagnosticKind::has_a_non_defaulted_parameter_after_a_defaulted_one>(
                            {}, ctx));
            }
        }
        RETURN_IF_ERROR(require_unique_names(names, ctx + " parameters"));

        return ok<Result>(std::move(type_names));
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

    auto validate_function(lispb::FunctionSchemaId const& function,
                           TypeRegistry const& types,
                           std::string const& ctx,
                           std::set<std::string>& signatures,
                           bool const soa_owner = false,
                           bool emit_cpp = true) -> DiagnosticId {
        using Result = DiagnosticId;

        auto const& functions{declarations_.functions};
        auto const& type_refs{declarations_.type_refs};

        if (auto const columns{functions.append_columns[function]}) {
            if (!soa_owner || functions.is_static[function] || functions.is_const[function] ||
                functions.is_constexpr[function] || !functions.body_lines[function].empty()) {
                return diagnostics_
                    .add<DiagnosticKind::
                             append_columns_requires_a_mutable_owner_function_without_a_body>({},
                                                                                              ctx);
            }
            if (columns->size() != functions.parameters[function].size()) {
                return diagnostics_
                    .add<DiagnosticKind::append_columns_requires_one_column_per_parameter>({}, ctx);
            }
            RETURN_IF_ERROR(require_unique_names(*columns, std::format("{} append columns", ctx)));

            for (auto const parameter : declarations_.items(functions.parameters[function])) {
                auto const type{declarations_.parameters.type[parameter]};
                auto const occurrence{graph_.resolved(module_, type)};
                auto const& occurrences{graph_.occurrences()};
                auto const form{occurrences.physical_form[occurrences.index(occurrence)]};
                if (form == PhysicalTypeForm::lvalue_reference ||
                    form == PhysicalTypeForm::rvalue_reference) {
                    return diagnostics_
                        .add<DiagnosticKind::
                                 append_columns_parameters_must_be_passed_by_value_before_growth>(
                            {}, ctx);
                }
            }
        }
        if (functions.is_constexpr[function] &&
            (functions.body_lines[function].empty() || functions.definition_in_source[function])) {
            return diagnostics_
                .add<DiagnosticKind::constexpr_function_requires_a_generated_header_body>({}, ctx);
        }
        if (functions.is_static[function] && functions.is_const[function]) {
            return diagnostics_.add<DiagnosticKind::must_not_be_both_static_and_const>({}, ctx);
        }
        if (functions.is_inline[function] && functions.definition_in_source[function]) {
            return diagnostics_
                .add<DiagnosticKind::must_not_be_both_inline_and_defined_in_the_source>({}, ctx);
        }
        if (functions.template_parameters[function] && functions.definition_in_source[function]) {
            return diagnostics_
                .add<DiagnosticKind::function_templates_must_be_defined_in_the_header>({}, ctx);
        }
        if (functions.template_parameters[function]) {
            RETURN_IF_ERROR(require_non_blank_value(*functions.template_parameters[function],
                                                    std::format("{} template parameters", ctx)));
        }
        if (functions.requires_clause[function]) {
            RETURN_IF_ERROR(require_non_blank_value(*functions.requires_clause[function],
                                                    std::format("{} requires clause", ctx)));
        }

        auto const return_type{functions.return_type[function]};
        RETURN_IF_ERROR(validate_type(return_type, ctx + " return"));

        if (functions.trailing_return_type[function]) {
            if (view(type_refs.name[return_type]) != "auto" ||
                !view(type_refs.suffix[return_type]).empty() || type_refs.nested[return_type]) {
                return diagnostics_
                    .add<DiagnosticKind::trailing_return_type_requires_an_auto_return>({}, ctx);
            }
            RETURN_IF_ERROR(validate_type(*functions.trailing_return_type[function],
                                          std::format("{} trailing return", ctx)));
        }
        auto const effective_return{functions.trailing_return_type[function]
                                        ? *functions.trailing_return_type[function]
                                        : return_type};
        auto const result{graph_.resolved(module_, effective_return)};
        auto const& occurrences{graph_.occurrences()};
        auto const occurrence_row{occurrences.index(result)};
        if (functions.append_columns[function] &&
            types.cpp_types.strings().view(occurrences.object_spelling[occurrence_row]) == "void") {
            return diagnostics_
                .add<DiagnosticKind::append_columns_must_return_a_row_index_or_row_id>({}, ctx);
        }
        if (functions.is_nodiscard[function] &&
            occurrences.physical_form[occurrence_row] == PhysicalTypeForm::value &&
            types.cpp_types.strings().view(occurrences.object_spelling[occurrence_row]) == "void") {
            return diagnostics_.add<DiagnosticKind::nodiscard_function_must_not_return_void>({},
                                                                                             ctx);
        }

        auto parameter_type_names_result{
            parameter_type_names(functions.parameters[function], types, ctx, emit_cpp)};
        RETURN_IF_ERROR(parameter_type_names_result);
        if (!signatures
                 .insert(signature(functions.name[function],
                                   std::move(*parameter_type_names_result),
                                   functions.is_const[function]))
                 .second) {
            return diagnostics_.add<DiagnosticKind::duplicate_signature>({}, ctx);
        }
        for (auto const dependency : declarations_.items(functions.dependencies[function])) {
            RETURN_IF_ERROR(validate_dependency(dependency, types, ctx));
        }
        return {};
    }

    auto validate_settings(lispb::ModuleSettingsId const& settings) -> DiagnosticId {
        using Result = DiagnosticId;

        auto const& modules{declarations_.module_settings_store};

        RETURN_IF_ERROR(require_value(text(modules.name[settings]), "Module name"));

        auto emits_cpp{module_.kind() != LanguageKeyword::schema_module};
        if (!emits_cpp) {
            for (auto const declaration : declarations_.expanded_declarations(module_)) {
                emits_cpp = emits_cpp || !generated_cpp_names(declarations_, declaration).empty();
            }
        }
        if (emits_cpp && text(modules.header[settings]).empty()) {
            return diagnostics_.add<DiagnosticKind::module_header_must_not_be_empty>(
                {}, text(modules.name[settings]));
        }
        if (modules.source[settings].has_value() && view(*modules.source[settings]).empty()) {
            return diagnostics_.add<DiagnosticKind::module_source_must_not_be_empty>(
                {}, text(modules.name[settings]));
        }
        if (modules.namespace_name[settings].has_value()) {
            RETURN_IF_ERROR(require_qualified_identifier(
                *modules.namespace_name[settings],
                std::format("Module '{}' namespace", text(modules.name[settings]))));
        }
        return {};
    }

    auto validate_initializer(SchemaInitializer initializer,
                              TypeRefId reference,
                              std::string const& context,
                              bool emit_cpp) -> DiagnosticId {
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
                return diagnostics_.add<DiagnosticKind::requires_a_boolean_initializer>({},
                                                                                        context);
            }
        } else if (integer.is_valid()) {
            if (kind != InitializerKind::integer) {
                return diagnostics_.add<DiagnosticKind::requires_an_integer_initializer>({},
                                                                                         context);
            }
            auto const number{values.integers[initializer.index]};
            auto const bits{static_cast<std::uint32_t>(bit_count(integer.width()))};
            auto const fits{integer.is_signed() ? packed_integer_fits_signed(number, bits)
                                                : packed_integer_fits_unsigned(number, bits)};
            if (!fits) {
                return diagnostics_.add<DiagnosticKind::integer_initializer_is_out_of_range>(
                    {}, context);
            }
        } else if (type == types.std.f32 || type == types.std.f64) {
            if (kind != InitializerKind::float64 && kind != InitializerKind::float32 &&
                kind != InitializerKind::integer) {
                return diagnostics_.add<DiagnosticKind::requires_a_numeric_initializer>({},
                                                                                        context);
            }
            if (kind == InitializerKind::float64 && type == types.std.f32 &&
                std::abs(values.float64_values[initializer.index]) >
                    std::numeric_limits<float>::max()) {
                return diagnostics_.add<DiagnosticKind::initializer_exceeds_float_range>({},
                                                                                         context);
            }
        }
        if (emit_cpp && kind == InitializerKind::integer) {
            auto const number{values.integers[initializer.index]};
            if (number.negative && !packed_integer_as_signed(number)) {
                return diagnostics_.add<DiagnosticKind::cpp_initializer_is_below_int64_min>({});
            }
        }
        return {};
    }

    auto validate_enum(lispb::DeclarationHandle const& schema) -> DiagnosticId {
        using Result = DiagnosticId;

        auto const& enums{declarations_.enums};
        auto const& enumerators{declarations_.enumerators};

        auto const name{text(enums.name[schema])};
        RETURN_IF_ERROR(require_identifier(name, "Enum name"));

        auto const enum_context{std::format("Enum '{}'", name)};

        auto const& domains{graph_.enum_domains()};
        auto const domain{domains.find(schema)};
        auto const domain_row{domains.index(domain)};
        if (enums.cpp_projection[schema] ||
            enums.signedness[schema] != schema::EnumSignedness::unspecified) {
            if (auto const overflow{domains.overflowing_enumerators.find(domain)};
                overflow != domains.overflowing_enumerators.end()) {
                return diagnostics_.add<DiagnosticKind::implicit_enumerator_overflow>(
                    {}, enum_context, overflow->second);
            }
            if (domains.minimum_value[domain_row] && !domains.minimum_required_bits[domain_row]) {
                auto const minimum{*domains.minimum_value[domain_row]};
                if (domains.signedness[domain_row] == schema::EnumSignedness::unsigned_ &&
                    minimum.negative) {
                    return diagnostics_.add<
                        DiagnosticKind::explicitly_unsigned_enum_domain_contains_negative_value>(
                        {}, enum_context, minimum);
                }
                return diagnostics_.add<DiagnosticKind::enum_domain_overflow>({}, enum_context);
            }
        }
        if (enums.bit_width[schema].has_value()) {
            if (domains.minimum_required_bits[domain_row].has_value() &&
                *domains.minimum_required_bits[domain_row] > enums.bit_width[schema]->get()) {
                return diagnostics_.add<DiagnosticKind::insufficient_enum_bit_width>(
                    {},
                    name,
                    *domains.minimum_required_bits[domain_row],
                    enums.bit_width[schema]->get());
            }
        }
        auto const helpers{declarations_.items(enums.helpers[schema])};
        for (auto const helper : helpers) {
            if (!is_schema_enum_helper(helper) || std::ranges::count(helpers, helper) != 1) {
                return diagnostics_.add<DiagnosticKind::has_an_invalid_or_duplicate_helper>(
                    {}, enum_context);
            }
        }
        if (std::ranges::contains(helpers, lispb::LanguageKeyword::formatter) &&
            !std::ranges::contains(helpers, lispb::LanguageKeyword::to_string)) {
            return diagnostics_.add<DiagnosticKind::enum_formatter_requires_the_to_string_helper>(
                {}, name);
        }
        if (enums.values[schema].empty()) {
            return diagnostics_.add<DiagnosticKind::must_have_values>({}, enum_context);
        }
        std::vector<std::string> value_names;
        std::vector<std::string> serialized_names;
        auto const enum_values{declarations_.items(enums.values[schema])};
        auto const value_count{enum_values.size()};
        if (std::ranges::contains(helpers, lispb::LanguageKeyword::cycle_next) ||
            std::ranges::contains(helpers, lispb::LanguageKeyword::cycle_previous)) {
            if (value_count == (enums.count[schema] ? 1u : 0u) ||
                domains.distinct_code_count[domain_row] != value_count) {
                return diagnostics_
                    .add<DiagnosticKind::enum_cycling_requires_real_values_with_known_unique_codes>(
                        {}, enum_context);
            }
            for (std::size_t index{}; index < value_count; ++index) {
                if (!domains.code(domain, index)) {
                    return diagnostics_.add<DiagnosticKind::enum_cycling_requires_known_codes>(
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
                return diagnostics_
                    .add<DiagnosticKind::enum_string_conversions_require_known_unique_codes>({},
                                                                                             name);
            }
        }
        auto const has_serialized_conversion{
            std::ranges::contains(helpers, lispb::LanguageKeyword::to_serialized_string) ||
            std::ranges::contains(helpers, lispb::LanguageKeyword::try_parse_serialized)};
        for (std::size_t index{}; index < value_count; ++index) {
            auto const value{enum_values[index]};
            RETURN_IF_ERROR(require_identifier(text(enumerators.name[value]),
                                               std::format("{} value name", enum_context)));

            value_names.push_back(text(enumerators.name[value]));
            auto const code{domains.code(domain, index)};
            RETURN_IF_ERROR(require_unique_names(enumerators.groups[value],
                                                 enum_context + " enumerator groups"));

            auto const groups{declarations_.items(enumerators.groups[value])};
            for (auto const group : groups) {
                RETURN_IF_ERROR(
                    require_identifier(text(group), std::format("{} group name", enum_context)));
            }
            if (code) {
                for (std::size_t previous{}; previous < index; ++previous) {
                    if (domains.code(domain, previous) == code &&
                        !std::ranges::is_permutation(
                            groups,
                            declarations_.items(enumerators.groups[enum_values[previous]]))) {
                        return diagnostics_.add<
                            DiagnosticKind::
                                aliases_with_the_same_numeric_value_must_have_identical_groups>(
                            {}, enum_context);
                    }
                }
            }
            if (enumerators.display_name[value].has_value()) {
                RETURN_IF_ERROR(require_value(*enumerators.display_name[value],
                                              std::format("{} value '{}' display name",
                                                          enum_context,
                                                          text(enumerators.name[value]))));
            }
            if (enumerators.serialized_name[value].has_value()) {
                RETURN_IF_ERROR(require_value(*enumerators.serialized_name[value],
                                              std::format("{} value '{}' serialized name",
                                                          enum_context,
                                                          text(enumerators.name[value]))));

                serialized_names.push_back(text(*enumerators.serialized_name[value]));
            } else if (has_serialized_conversion &&
                       (!enums.count[schema].has_value() ||
                        enumerators.name[value] != *enums.count[schema])) {
                return diagnostics_.add<DiagnosticKind::value_requires_a_serialized_name>(
                    {}, enum_context, text(enumerators.name[value]));
            }
        }
        RETURN_IF_ERROR(require_unique_names(value_names, enum_context + " values"));

        RETURN_IF_ERROR(require_unique_names(serialized_names,
                                             std::format("{} serialized names", enum_context)));

        auto const contiguous_groups{declarations_.items(enums.contiguous_groups[schema])};
        RETURN_IF_ERROR(require_unique_names(enums.contiguous_groups[schema],
                                             std::format("{} contiguous groups", enum_context)));

        for (auto const group : contiguous_groups) {
            RETURN_IF_ERROR(
                require_identifier(text(group), std::format("{} contiguous group", enum_context)));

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
                    return diagnostics_.add<DiagnosticKind::requires_resolved_numeric_codes>(
                        {}, context);
                }
                if (member) {
                    codes.push_back(*code);
                }
            }
            if (!found) {
                return diagnostics_.add<DiagnosticKind::is_unknown>({}, context);
            }
            if (codes.empty()) {
                return diagnostics_.add<DiagnosticKind::has_no_non_count_members>({}, context);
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
                    return diagnostics_.add<DiagnosticKind::has_a_gap_in_its_numeric_values>(
                        {}, context);
                }
            }
        }

        auto count_value{enum_values.end()};
        if (enums.count[schema].has_value()) {
            RETURN_IF_ERROR(require_identifier(*enums.count[schema], enum_context + " count"));

            count_value =
                std::find_if(enum_values.begin(), enum_values.end(), [&](auto const value) {
                    return enumerators.name[value] == *enums.count[schema];
                });
            if (count_value == enum_values.end()) {
                return diagnostics_.add<DiagnosticKind::count_does_not_name_an_enum_value>(
                    {}, enum_context, text(*enums.count[schema]));
            }
            if (std::next(count_value) != enum_values.end()) {
                return diagnostics_.add<DiagnosticKind::count_must_be_the_final_enum_value>(
                    {}, enum_context);
            }
            if (count_value == enum_values.begin()) {
                return diagnostics_.add<DiagnosticKind::count_must_follow_at_least_one_value>(
                    {}, enum_context);
            }
        }
        if (enums.enum_array[schema]) {
            if (enums.count[schema].has_value()) {
                return diagnostics_.add<DiagnosticKind::enum_array_count_sentinel>({}, name);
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
                    return diagnostics_.add<
                        DiagnosticKind::enum_array_enum_value_must_have_the_zero_based_contiguous>(
                        {}, name, text(value_name), index);
                }
            }
        }
        return {};
    }

    auto validate_enum_array(DeclarationHandle array) -> DiagnosticId {
        using Result = DiagnosticId;

        auto const& arrays{declarations_.enum_arrays};
        auto const name{text(arrays.name[array])};
        RETURN_IF_ERROR(require_identifier(name, "Enum-array name"));

        auto const context{std::format("Enum-array '{}'", name)};
        RETURN_IF_ERROR(validate_type(arrays.index_type[array], context + " index"));

        RETURN_IF_ERROR(validate_type(arrays.value_type[array], context + " value"));

        auto const& occurrences{graph_.occurrences()};
        auto const index{graph_.resolved(module_, arrays.index_type[array])};
        auto const source{graph_.source_declaration(occurrences.type[index])};
        if (!source.value || source.kind() != LanguageKeyword::enum_ ||
            !declarations_.enums.enum_array[source] ||
            occurrences.physical_form[index] != PhysicalTypeForm::value ||
            !occurrences.physical_flags[index].names_semantic_type()) {
            return diagnostics_.add<DiagnosticKind::index_must_be_an_enum_with_enum_array_true>(
                {}, context);
        }

        auto const value{graph_.resolved(module_, arrays.value_type[array])};
        if (graph_.definition(occurrences.type[value]).kind() ==
            schema::TypeDefinitionKind::enum_array) {
            return diagnostics_.add<DiagnosticKind::cannot_contain_another_enum_array>({}, context);
        }
        return {};
    }

    auto validate_record_groups(DeclarationHandle record) -> DiagnosticId {
        using Result = DiagnosticId;

        auto const& records{declarations_.records};
        auto const& children{declarations_.child_occurrences};
        auto const members{declarations_.items(records.members[record])};
        auto const groups{declarations_.items(records.groups[record])};
        if (groups.empty()) {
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
            RETURN_IF_ERROR(require_identifier(name, context));

            auto const title{title_case_identifier(name)};
            for (auto const& generated :
                 {title, "Const" + title, "unpack_" + snake_case_type_name(title, false)}) {
                RETURN_IF_ERROR(require_identifier(generated, context));

                if (std::ranges::contains(cpp_names, generated)) {
                    return diagnostics_
                        .add<DiagnosticKind::conflicts_with_generated_or_declared_name>(
                            {}, context, generated);
                }
                cpp_names.push_back(generated);
            }

            if (group.members.empty()) {
                return diagnostics_.add<DiagnosticKind::must_select_at_least_one_field>({},
                                                                                        context);
            }
        }
        return {};
    }

    auto validate_record(lispb::DeclarationHandle const& record, TypeRegistry const& types)
        -> DiagnosticId {
        using Result = DiagnosticId;

        auto const& records{declarations_.records};
        auto const& members{declarations_.child_occurrences};
        auto const& functions{declarations_.functions};

        RETURN_IF_ERROR(require_identifier(text(records.name[record]), "Record name"));

        auto const record_context{std::format("Record '{}'", text(records.name[record]))};
        RETURN_IF_ERROR(validate_export_specifier(
            records.export_specifier[record], std::format("{} export specifier", record_context)));

        if (records.packed[record] &&
            (records.generate_member_names[record] || records.constraint_policy[record] ||
             !records.functions[record].empty())) {
            return diagnostics_
                .add<DiagnosticKind::
                         packed_record_does_not_support_native_record_member_names_constraints>({});
        }
        if (records.generate_member_names[record]) {
            auto const record_name{text(records.name[record]) +
                                   (records.constraint_policy[record] ? "Value" : "")};
            if (record_name == "member_names") {
                return diagnostics_
                    .add<DiagnosticKind::generated_member_names_conflicts_with_record_name>(
                        {}, record_name);
            }
            auto const check_name = [&](StringId name) -> DiagnosticId {
                auto const value{text(name)};
                if (value == "member_names") {
                    return diagnostics_
                        .add<DiagnosticKind::generated_member_names_conflicts_with_member_name>(
                            {}, value);
                }
                return {};
            };
            for (auto const id : declarations_.items(records.members[record])) {
                RETURN_IF_ERROR(check_name(members.name[id]));
            }
            for (auto const id : declarations_.items(records.functions[record])) {
                RETURN_IF_ERROR(check_name(functions.name[id]));
            }
        }
        if (records.constraint_policy[record]) {
            RETURN_IF_ERROR(require_qualified_identifier(*records.constraint_policy[record],
                                                         "Record constraint policy"));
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
            RETURN_IF_ERROR(require_identifier(text(members.name[member]),
                                               std::format("{} member name", record_context)));

            member_names.push_back(text(members.name[member]));
            RETURN_IF_ERROR(validate_type(members.type[member], ctx));

            if (auto const key{members.enum_accessor[member]}) {
                auto enumeration_result{
                    graph_.find_reference(diagnostics_, key->enumeration, module_)};
                RETURN_IF_ERROR(enumeration_result);
                auto const enumeration{*enumeration_result};
                if (!enumeration || graph_.definition(*enumeration).kind() !=
                                        schema::TypeDefinitionKind::enumeration) {
                    return diagnostics_.add<DiagnosticKind::enum_accessor_requires_a_declared_enum>(
                        {}, ctx);
                }
                auto const& domains{graph_.enum_domains()};
                auto const domain{domains.find(graph_.source_declaration(*enumeration))};
                auto const values{domains.values(domain)};
                auto const found{std::ranges::find_if(values, [&](auto value) {
                    return declarations_.enumerators.name[value] == key->enumerator;
                })};
                if (found == values.end()) {
                    return diagnostics_.add<DiagnosticKind::unknown_accessor_enumerator>(
                        {}, ctx, text(key->enumerator));
                }
                auto const code{domains.code(domain, found - values.begin())};
                if (!accessor_keys
                         .emplace(*enumeration,
                                  code ? lispb::to_string(*code) : text(key->enumerator))
                         .second) {
                    return diagnostics_.add<DiagnosticKind::duplicate_enum_accessor_key>(
                        {}, ctx, text(key->enumerator));
                }
            }
            if (records.packed[record] && (members.s7[member].minimum.kind != BoundKind::absent ||
                                           members.s7[member].maximum.kind != BoundKind::absent)) {
                return diagnostics_
                    .add<DiagnosticKind::packed_member_bounds_belong_to_its_scalar_definition>({},
                                                                                               ctx);
            }
            if (members.relationship[member].has_value()) {
                RETURN_IF_ERROR(validate_semantic_relation(*members.relationship[member],
                                                           ctx + " relationship"));
            }
            if (members.count[member] == 0) {
                return diagnostics_.add<DiagnosticKind::count_must_be_greater_than_zero>({}, ctx);
            }
        }
        RETURN_IF_ERROR(require_unique_names(member_names, record_context + " members"));

        RETURN_IF_ERROR(validate_record_groups(record));

        if (!accessor_keys.empty()) {
            for (auto const name : {"get", "set"}) {
                if (view(records.name[record]) == name ||
                    std::ranges::contains(member_names, name)) {
                    return diagnostics_.add<DiagnosticKind::enum_accessor_conflicts_with>(
                        {}, record_context, name);
                }
            }
        }
        for (auto const member : declarations_.items(records.members[record])) {
            auto const initializer{members.initializer[member]};
            if (initializer.kind != InitializerKind::absent &&
                initializer.kind != InitializerKind::type_default) {
                RETURN_IF_ERROR(validate_initializer(
                    initializer,
                    members.type[member],
                    std::format("{} member {}", record_context, text(members.name[member])),
                    records.cpp_projection[record] && !records.packed[record]));
            }
            if (initializer.kind == InitializerKind::target &&
                view(declarations_.initializers.texts[initializer.index]).find_first_of(";\r\n#") !=
                    std::string::npos) {
                return diagnostics_.add<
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
                RETURN_IF_ERROR(require_identifier(function_name, ctx));
            }
            if (function_name == text(records.name[record]) ||
                std::ranges::find(member_names, function_name) != member_names.end()) {
                return diagnostics_.add<DiagnosticKind::collides_with_a_member_or_owning_type>({},
                                                                                               ctx);
            }
            RETURN_IF_ERROR(
                validate_function(function,
                                  types,
                                  ctx,
                                  signatures,
                                  false,
                                  records.cpp_projection[record] && !records.packed[record]));

            if (functions.definition_in_source[function] ||
                functions.template_parameters[function] || functions.requires_clause[function]) {
                return diagnostics_.add<
                    DiagnosticKind::requires_an_ordinary_header_method_or_bodyless_declaration>(
                    {}, ctx);
            }
        }
        return {};
    }

    auto validate_tagged_union(DeclarationHandle const owner) -> DiagnosticId {
        using Result = DiagnosticId;

        auto const& unions{declarations_.tagged_unions};
        auto const name{text(unions.name[owner])};
        RETURN_IF_ERROR(require_identifier(name, "Tagged union name"));

        RETURN_IF_ERROR(
            validate_export_specifier(unions.export_specifier[owner],
                                      std::format("Tagged union '{}' export specifier", name)));

        auto const tag{unions.tag_enum[owner]};
        auto const& domains{graph_.enum_domains()};
        auto const domain{domains.find(tag)};
        auto const& children{declarations_.child_occurrences};
        std::set<StringId> case_names;
        for (auto const child : declarations_.items(unions.cases[owner])) {
            if (!case_names.insert(children.name[child]).second) {
                return diagnostics_.add<DiagnosticKind::duplicate_tagged_union_case>(
                    {}, text(children.name[child]));
            }
            if (children.type[child].value != 0) {
                RETURN_IF_ERROR(
                    validate_type(children.type[child],
                                  std::format("{} case {}", name, text(children.name[child]))));

                if (unions.cpp_projection[owner]) {
                    RETURN_IF_ERROR(
                        require_identifier(soa_namespace_name(text(children.name[child])),
                                           std::format("{} case accessor", name)));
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
                return diagnostics_
                    .add<DiagnosticKind::tagged_union_needs_unique_nonnegative_numeric_tag_codes>(
                        {}, name);
            }
            auto const live{!enumerators.sentinel[value] && domains.count_value[domain] != value};
            if (live != case_names.contains(enumerators.name[value])) {
                return diagnostics_
                    .add<DiagnosticKind::tagged_union_must_have_one_case_per_live_tag>(
                        {}, name, text(enumerators.name[value]));
            }
        }
        if (domains.signedness[domain] == schema::EnumSignedness::signed_) {
            return diagnostics_.add<DiagnosticKind::tagged_union_requires_an_unsigned_tag>({},
                                                                                           name);
        }
        return {};
    }

    auto validate_integer_domain(bool const signedness,
                                 PackedIntegerValue const minimum_value,
                                 PackedIntegerValue const maximum_value,
                                 std::optional<BitWidth> const bit_width,
                                 SchemaRange<PackedNamedCodeId> const named_codes,
                                 std::string const& ctx) -> DiagnosticId {
        using Result = DiagnosticId;

        if (maximum_value < minimum_value) {
            return diagnostics_.add<DiagnosticKind::minimum_exceeds_maximum>({}, ctx);
        }
        if (!signedness && minimum_value.negative) {
            return diagnostics_.add<DiagnosticKind::unsigned_domain_contains_a_negative_value>({},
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
            RETURN_IF_ERROR(require_identifier(text(name), code_context + " name"));

            if (!code_names.insert(name).second) {
                return diagnostics_.add<DiagnosticKind::has_duplicate_code>({}, ctx, text(name));
            }
            if (!code_values.insert(value).second) {
                return diagnostics_.add<DiagnosticKind::has_duplicate_code_value>({}, ctx, value);
            }
            if (!signedness && value.negative) {
                return diagnostics_.add<DiagnosticKind::is_negative_in_an_unsigned_domain>(
                    {}, code_context);
            }
            auto const inside_live_range{minimum_value <= value && value <= maximum_value};
            if (sentinel == inside_live_range) {
                if (sentinel) {
                    return diagnostics_
                        .add<DiagnosticKind::sentinel_must_be_outside_the_live_range>({},
                                                                                      code_context);
                }
                return diagnostics_.add<DiagnosticKind::non_sentinel_must_be_inside_the_live_range>(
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
            return diagnostics_
                .add<DiagnosticKind::domain_does_not_fit_the_supported_1_64_bit_range>({}, ctx);
        }
        if (bit_width.has_value() && *bit_width < *minimum_bits) {
            return diagnostics_.add<DiagnosticKind::bit_width_is_smaller_than_the_required_bits>(
                {}, ctx, bit_width->get(), *minimum_bits);
        }
        return {};
    }

    auto validate_integer_scalar(lispb::DeclarationHandle const& scalar) -> DiagnosticId {
        using Result = DiagnosticId;

        auto const& representations{declarations_.integer_scalars};
        auto const ctx{std::format("Integer scalar '{}'", text(representations.name[scalar]))};
        RETURN_IF_ERROR(
            require_identifier(text(representations.name[scalar]), "Integer scalar name"));

        if (representations.relationship[scalar].has_value()) {
            RETURN_IF_ERROR(validate_semantic_relation(*representations.relationship[scalar],
                                                       ctx + " relationship"));

            auto const relation_kind{
                declarations_.semantic_relations.kind[*representations.relationship[scalar]]};
            if (is_schema_relation_unsigned_index_relation(relation_kind) &&
                representations.signedness[scalar]) {
                return diagnostics_
                    .add<DiagnosticKind::relationship_s_requires_an_unsigned_integer_scalar>(
                        {}, ctx, relation_kind);
            }
        }
        return {};
    }

    auto validate_soa(lispb::ModuleHandle const& module,
                      std::span<lispb::DeclarationHandle const> schemas,
                      TypeRegistry const& types) -> DiagnosticId {
        using Result = DiagnosticId;

        auto const& soas{declarations_.soas};
        auto const& members{declarations_.soa_members};
        auto const& functions{declarations_.functions};

        for (auto const& schema : schemas) {
            auto const schema_name{text(soas.name[schema])};
            RETURN_IF_ERROR(require_identifier(schema_name, "SOA name"));

            auto const ctx{std::format("SOA '{}'", schema_name)};
            RETURN_IF_ERROR(
                require_identifier(soa_namespace_name(schema_name), ctx + " namespace"));

            if (soas.field_mask_name[schema].has_value() !=
                soas.field_enum_name[schema].has_value()) {
                return diagnostics_
                    .add<DiagnosticKind::soa_must_specify_both_field_mask_name_and_field_enum>(
                        {}, schema_name);
            }
            if (soas.field_mask_name[schema].has_value()) {
                RETURN_IF_ERROR(
                    require_identifier(*soas.field_mask_name[schema],
                                       std::format("SOA '{}' field mask", schema_name)));

                RETURN_IF_ERROR(
                    require_identifier(*soas.field_enum_name[schema],
                                       std::format("SOA '{}' field enum", schema_name)));
            }
            if (soas.members[schema].empty()) {
                return diagnostics_.add<DiagnosticKind::table_must_have_columns>({}, schema_name);
            }
            std::vector<std::string> member_names;
            if (soas.equivalent_constructor[schema] && !soas.equivalent_type[schema]) {
                return diagnostics_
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
                        return diagnostics_
                            .add<DiagnosticKind::
                                     soa_equivalent_member_mapping_requires_an_equivalent_type>({});
                    }
                } else if (members.equivalent_accessor[member_row]) {
                    return diagnostics_
                        .add<DiagnosticKind::soa_equivalent_accessor_requires_a_member_mapping>({});
                }
                auto const ctx{
                    std::format("Table '{}' column '{}'", schema_name, text(members.name[member]))};
                member_names.push_back(text(members.name[member]));
                RETURN_IF_ERROR(
                    require_identifier(text(members.name[member]),
                                       std::format("Table '{}' column name", schema_name)));

                RETURN_IF_ERROR(reject_generated_name_collision(
                    text(members.name[member]),
                    std::format("Table '{}' column name", schema_name),
                    true));

                RETURN_IF_ERROR(validate_type(members.type[member], ctx));

                if (members.relationship[member].has_value()) {
                    RETURN_IF_ERROR(validate_semantic_relation(*members.relationship[member],
                                                               ctx + " relationship"));
                }
                if (soas.field_mask_name[schema].has_value() &&
                    declarations_.type_refs.name[members.type[member]] ==
                        *soas.field_mask_name[schema]) {
                    ++mask_storage_member_count;
                    if (graph_.nested_table(graph_.resolved(module, members.type[member])).value) {
                        return diagnostics_
                            .add<DiagnosticKind::soa_field_mask_storage_must_be_a_leaf_column>(
                                {}, schema_name);
                    }
                }
                if (!members.mask_dimensions[member].empty() && !members.mask_field[member]) {
                    return diagnostics_
                        .add<DiagnosticKind::table_column_has_mask_dimensions_but_is_not_a_mask>(
                            {}, schema_name, text(members.name[member]));
                }
                if (members.mask_field[member]) {
                    ++mask_field_count;
                    if (!soas.field_mask_name[schema].has_value()) {
                        return diagnostics_.add<
                            DiagnosticKind::table_column_is_a_mask_field_without_a_generated_field>(
                            {}, schema_name, text(members.name[member]));
                    }
                    if (graph_.nested_table(graph_.resolved(module, members.type[member])).value) {
                        return diagnostics_
                            .add<DiagnosticKind::soa_mask_field_must_be_a_leaf_column>(
                                {}, schema_name, text(members.name[member]));
                    }
                    std::vector<StringId> dimension_names;
                    for (auto const dimension :
                         declarations_.items(members.mask_dimensions[member])) {
                        auto const index_name{
                            declarations_.soa_mask_dimensions.index_name[dimension]};
                        RETURN_IF_ERROR(require_identifier(
                            index_name, std::format("SOA '{}' mask dimension index", schema_name)));

                        RETURN_IF_ERROR(require_value(
                            text(declarations_.soa_mask_dimensions.extent[dimension]),
                            std::format("SOA '{}' mask dimension extent", schema_name)));

                        if (std::ranges::contains(dimension_names, index_name)) {
                            return diagnostics_
                                .add<DiagnosticKind::soa_mask_field_has_duplicate_dimension_names>(
                                    {}, schema_name, text(members.name[member]));
                        }
                        dimension_names.push_back(index_name);
                    }
                }
            }
            if (soas.field_mask_name[schema].has_value() && mask_storage_member_count != 1) {
                return diagnostics_
                    .add<DiagnosticKind::soa_must_have_exactly_one_array_member_of_its_field>(
                        {}, schema_name);
            }
            if (soas.field_mask_name[schema].has_value() && mask_field_count == 0) {
                return diagnostics_
                    .add<DiagnosticKind::soa_generated_field_mask_must_contain_at_least_one_field>(
                        {}, schema_name);
            }
            if (mapped_members != 0 && mapped_members != member_names.size()) {
                return diagnostics_
                    .add<DiagnosticKind::soa_equivalent_member_mappings_must_cover_every_column>(
                        {});
            }
            RETURN_IF_ERROR(
                require_unique_names(member_names, std::format("Table '{}' columns", schema_name)));

            RETURN_IF_ERROR(
                validate_export_specifier(soas.export_specifier[schema],
                                          std::format("SOA '{}' export specifier", schema_name)));

            for (auto const declaration : declarations_.items(soas.using_declarations[schema])) {
                RETURN_IF_ERROR(require_non_blank_value(
                    declaration, std::format("SOA '{}' using declaration", schema_name)));
            }
            if (soas.equivalent_type[schema].has_value()) {
                RETURN_IF_ERROR(validate_type(*soas.equivalent_type[schema],
                                              std::format("SOA '{}' equivalent", schema_name)));
            }
            auto validate_functions = [&](SchemaRange<FunctionSchemaId> function_ids,
                                          std::set<std::string>& function_signatures,
                                          bool const read_only,
                                          bool const owner = false) -> DiagnosticId {
                using Result = DiagnosticId;

                for (auto const function : declarations_.items(function_ids)) {
                    auto const ctx{std::format(
                        "SOA '{}' function '{}'", schema_name, text(functions.name[function]))};
                    RETURN_IF_ERROR(
                        validate_function(function, types, ctx, function_signatures, owner));

                    if (auto const columns{functions.append_columns[function]}) {
                        auto const declared{declarations_.items(soas.members[schema])};
                        for (auto const column : declarations_.items(*columns)) {
                            auto const found{std::ranges::find(declared, column, [&](auto member) {
                                return members.name[member];
                            })};
                            if (found == declared.end() ||
                                graph_.nested_table(graph_.resolved(module, members.type[*found]))
                                    .value) {
                                return diagnostics_.add<
                                    DiagnosticKind::append_column_must_name_a_direct_array_member>(
                                    {}, ctx, text(column));
                            }
                        }
                    }
                    if (read_only && !functions.is_const[function] &&
                        !functions.is_static[function]) {
                        return diagnostics_
                            .add<DiagnosticKind::read_only_view_functions_must_be_const>({}, ctx);
                    }
                    if (functions.definition_in_source[function] &&
                        !declarations_.module_settings_store
                             .source[declarations_.normal_modules.settings[module]]) {
                        return diagnostics_
                            .add<DiagnosticKind::out_of_line_function_requires_a_source_output>(
                                {}, ctx);
                    }
                    if (functions.is_static[function] &&
                        std::ranges::any_of(declarations_.items(functions.body_lines[function]),
                                            [&](auto const line) {
                                                return view(line).find("$column(") !=
                                                       std::string::npos;
                                            })) {
                        return diagnostics_
                            .add<DiagnosticKind::static_function_cannot_access_a_receiver_column>(
                                {}, ctx);
                    }
                    auto& body{bodies[schema][function]};
                    RETURN_IF_ERROR(
                        resolve_soa_body(diagnostics_, graph_, module, schema, function, body));
                    RETURN_IF_ERROR(
                        require_identifier(text(functions.name[function]),
                                           std::format("SOA '{}' function name", schema_name)));

                    if (text(functions.name[function]) == schema_name) {
                        return diagnostics_.add<DiagnosticKind::collides_with_its_owning_type>({},
                                                                                               ctx);
                    }
                    RETURN_IF_ERROR(reject_generated_name_collision(
                        text(functions.name[function]), ctx, false));
                }
                return {};
            };
            std::set<std::string> owner_signatures;
            std::set<std::string> view_signatures;
            RETURN_IF_ERROR(
                validate_functions(soas.functions[schema], owner_signatures, false, true));

            RETURN_IF_ERROR(
                validate_functions(soas.const_view_functions[schema], view_signatures, true));

            RETURN_IF_ERROR(
                validate_functions(soas.mutable_view_functions[schema], view_signatures, false));
        }
        for (auto const& root : schemas) {
            std::set<std::string> flattened_names;
            auto visit = [&](auto&& self,
                             lispb::DeclarationHandle schema,
                             lispb::ModuleHandle current_module,
                             std::string const& prefix) -> DiagnosticId {
                using Result = DiagnosticId;

                for (auto const member : declarations_.items(soas.members[schema])) {
                    auto const flattened{
                        prefix.empty() ? text(members.name[member])
                                       : std::format("{}_{}", prefix, text(members.name[member]))};
                    if (flattened == "column_count" || flattened.contains("__") ||
                        flattened.back() == '_') {
                        return diagnostics_
                            .add<DiagnosticKind::
                                     single_allocation_leaf_would_generate_reserved_identifiers>(
                                {}, flattened);
                    }
                    auto const child{
                        graph_.nested_table(graph_.resolved(current_module, members.type[member]))};
                    if (text(members.name[member]) == "validate" ||
                        text(members.name[member]) == "capacity_blocks") {
                        return diagnostics_
                            .add<DiagnosticKind::member_collides_with_compact_view_api>(
                                {}, text(members.name[member]));
                    }
                    if (!child.value) {
                        if (!flattened_names.insert(flattened).second) {
                            return diagnostics_.add<
                                DiagnosticKind::single_allocation_flattened_leaf_name_collision>(
                                {}, flattened);
                        }
                        continue;
                    }
                    RETURN_IF_ERROR(self(self, child, graph_.declaration_module(child), flattened));
                }
                return {};
            };
            RETURN_IF_ERROR(visit(visit, root, module, {}));
        }
        return {};
    }

    auto validate_facade(lispb::DeclarationHandle const& facade,
                         lispb::ModuleSettingsId const& settings,
                         TypeRegistry const& types) -> DiagnosticId {
        using Result = DiagnosticId;

        auto const& facades{declarations_.facades};
        auto const& methods{declarations_.facade_methods};
        auto const facade_context{std::format("Facade '{}'", text(facades.name[facade]))};

        RETURN_IF_ERROR(require_identifier(text(facades.name[facade]), "Facade name"));

        RETURN_IF_ERROR(require_identifier(text(facades.target_member_name[facade]),
                                           std::format("{} target member", facade_context)));

        RETURN_IF_ERROR(validate_type(facades.target_type[facade], facade_context + " target"));

        if (facades.methods[facade].empty()) {
            return diagnostics_.add<DiagnosticKind::must_have_methods>({}, facade_context);
        }
        if (facades.definitions_in_source[facade] &&
            !declarations_.module_settings_store.source[settings].has_value()) {
            return diagnostics_.add<DiagnosticKind::definitions_in_source_require_a_source_output>(
                {}, facade_context);
        }

        RETURN_IF_ERROR(require_unique_names(facades.friends[facade], facade_context + " friends"));

        for (auto const friend_name : declarations_.items(facades.friends[facade])) {
            auto name{view(friend_name)};
            if (name.starts_with("::")) {
                name.remove_prefix(2);
            }
            RETURN_IF_ERROR(require_qualified_identifier(name, facade_context + " friend"));
        }
        RETURN_IF_ERROR(validate_export_specifier(
            facades.export_specifier[facade], std::format("{} export specifier", facade_context)));

        if (facades.reference_target[facade] && !facades.validation_lines[facade].empty()) {
            return diagnostics_
                .add<DiagnosticKind::reference_targets_cannot_have_target_validation>(
                    {}, facade_context);
        }
        if (text(facades.target_member_name[facade]) == "bind") {
            return diagnostics_.add<DiagnosticKind::target_member_collides_with_bind>(
                {}, facade_context);
        }
        for (auto const dependency : declarations_.items(facades.validation_dependencies[facade])) {
            RETURN_IF_ERROR(validate_dependency(dependency, types, facade_context));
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
            RETURN_IF_ERROR(require_identifier(text(methods.name[method]),
                                               std::format("{} method name", facade_context)));

            if (text(methods.name[method]) == text(facades.target_member_name[facade]) ||
                text(methods.name[method]) == text(facades.name[facade])) {
                return diagnostics_.add<DiagnosticKind::method_collides_with_a_generated_member>(
                    {}, facade_context, text(methods.name[method]));
            }
            if (methods.target_name[method].has_value()) {
                for (auto const component :
                     view(*methods.target_name[method]) | std::views::split('.')) {
                    RETURN_IF_ERROR(
                        require_identifier(std::string_view{component.begin(), component.end()},
                                           std::format("{} method target name", facade_context)));
                }
                RETURN_IF_ERROR(
                    require_value(*methods.target_name[method],
                                  std::format("{} method target name", facade_context)));
            }
            RETURN_IF_ERROR(validate_type(
                methods.return_type[method],
                std::format("{} method '{}' return", facade_context, text(methods.name[method]))));

            auto const ctx{
                std::format("{} method '{}'", facade_context, text(methods.name[method]))};
            auto parameter_types_result{
                parameter_type_names(methods.parameters[method], types, ctx)};
            RETURN_IF_ERROR(parameter_types_result);
            auto const parameter_types{std::move(*parameter_types_result)};
            auto const method_signature{
                signature(methods.name[method], parameter_types, methods.is_const[method])};
            if (!method_signatures.insert(method_signature).second) {
                return diagnostics_.add<DiagnosticKind::duplicate_signature>({}, ctx);
            }
        }
        return {};
    }

    auto validate_settings_module(lispb::ModuleHandle const& module, TypeRegistry const& types)
        -> DiagnosticId {
        using Result = DiagnosticId;

        auto const& modules{declarations_.settings_modules};
        auto const& settings{declarations_.settings};
        auto const& controls{declarations_.setting_controls};
        auto const& categories{declarations_.setting_categories};

        auto const ctx{
            std::format("Settings module '{}'",
                        text(declarations_.module_settings_store.name[modules.settings[module]]))};
        if (!declarations_.module_settings_store.source[modules.settings[module]].has_value()) {
            return diagnostics_.add<DiagnosticKind::must_have_a_source_output>({}, ctx);
        }
        RETURN_IF_ERROR(require_identifier(text(modules.state_name[module]),
                                           std::format("{} state name", ctx)));

        RETURN_IF_ERROR(validate_export_specifier(modules.export_specifier[module],
                                                  std::format("{} export specifier", ctx)));

        if (modules.categories[module].empty()) {
            return diagnostics_.add<DiagnosticKind::must_have_categories>({}, ctx);
        }
        if (modules.settings_list[module].empty()) {
            return diagnostics_.add<DiagnosticKind::must_have_settings>({}, ctx);
        }

        std::set<std::string> category_names;
        for (auto const category : declarations_.items(modules.categories[module])) {
            RETURN_IF_ERROR(require_identifier(text(categories.name[category]),
                                               std::format("{} category name", ctx)));

            RETURN_IF_ERROR(require_value(text(categories.label[category]),
                                          std::format("{} category label", ctx)));

            if (!category_names.insert(text(categories.name[category])).second) {
                return diagnostics_.add<DiagnosticKind::has_duplicate_category>(
                    {}, ctx, text(categories.name[category]));
            }
        }

        std::set<std::string> setting_names;
        for (auto const setting : declarations_.items(modules.settings_list[module])) {
            auto const control{settings.control[setting]};
            auto const setting_context{
                std::format("{} setting '{}'", ctx, text(settings.name[setting]))};
            RETURN_IF_ERROR(
                require_identifier(text(settings.name[setting]), setting_context + " name"));

            if (!setting_names.insert(text(settings.name[setting])).second) {
                return diagnostics_.add<DiagnosticKind::has_duplicate_setting>(
                    {}, ctx, text(settings.name[setting]));
            }
            RETURN_IF_ERROR(
                require_value(text(settings.label[setting]), setting_context + " label"));

            if (settings.tooltip[setting].has_value()) {
                RETURN_IF_ERROR(
                    require_value(*settings.tooltip[setting], setting_context + " tooltip"));
            }
            if (!category_names.contains(text(settings.category[setting]))) {
                return diagnostics_.add<DiagnosticKind::has_unknown_category>(
                    {}, setting_context, text(settings.category[setting]));
            }
            RETURN_IF_ERROR(
                validate_type(settings.value_type[setting], setting_context + " value"));

            if (controls.options_provider[control].has_value()) {
                RETURN_IF_ERROR(
                    require_identifier(*controls.options_provider[control],
                                       std::format("{} options provider", setting_context)));
            }
            if (controls.availability_provider[control].has_value()) {
                RETURN_IF_ERROR(
                    require_identifier(*controls.availability_provider[control],
                                       std::format("{} availability provider", setting_context)));
            }

            auto const has_range{controls.minimum[control].has_value() ||
                                 controls.maximum[control].has_value() ||
                                 controls.step[control].has_value()};
            if (is_schema_setting_control_range(controls.kind[control])) {
                if (!controls.minimum[control].has_value() ||
                    !controls.maximum[control].has_value() || !controls.step[control].has_value()) {
                    return diagnostics_.add<DiagnosticKind::range_requires_min_max_and_step>(
                        {}, setting_context);
                }
                if (*controls.minimum[control] >= *controls.maximum[control] ||
                    *controls.step[control] <= 0.0) {
                    return diagnostics_.add<DiagnosticKind::has_an_invalid_range>({},
                                                                                  setting_context);
                }
            } else if (has_range) {
                return diagnostics_.add<DiagnosticKind::non_range_control_has_range_values>(
                    {}, setting_context);
            }
            if (controls.kind[control] == lispb::LanguageKeyword::choice &&
                !controls.options_provider[control].has_value()) {
                return diagnostics_.add<DiagnosticKind::choice_requires_an_options_provider>(
                    {}, setting_context);
            }
            if (controls.kind[control] == lispb::LanguageKeyword::custom) {
                if (!controls.custom_row[control].has_value()) {
                    return diagnostics_.add<DiagnosticKind::custom_control_requires_custom_row>(
                        {}, setting_context);
                }
                RETURN_IF_ERROR(require_identifier(*controls.custom_row[control],
                                                   std::format("{} custom row", setting_context)));

            } else if (controls.custom_row[control].has_value()) {
                return diagnostics_.add<DiagnosticKind::non_custom_control_has_custom_row>(
                    {}, setting_context);
            }
            auto const type{
                std::string{types.cpp_types.spelling(resolved_type(settings.value_type[setting]))}};
            if (controls.kind[control] == lispb::LanguageKeyword::toggle && type != "bool") {
                return diagnostics_.add<DiagnosticKind::toggle_value_type_must_be_bool>(
                    {}, setting_context);
            }
            if (controls.kind[control] == lispb::LanguageKeyword::float_range && type != "float") {
                return diagnostics_.add<DiagnosticKind::float_range_value_type_must_be_float>(
                    {}, setting_context);
            }
            if (controls.kind[control] == lispb::LanguageKeyword::integer_range &&
                type != "std::int32_t") {
                return diagnostics_
                    .add<DiagnosticKind::integer_range_value_type_must_be_std_int32_t>(
                        {}, setting_context);
            }
        }
        return {};
    }

    auto validate_normal_module(lispb::ModuleHandle const& module,

                                std::map<std::string, DeclarationHandle>& generated_names)
        -> DiagnosticId {
        using Result = DiagnosticId;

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
                return diagnostics_.add<DiagnosticKind::duplicate_declaration_name_in_module>(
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
                    return diagnostics_.add<DiagnosticKind::generated_cpp_name_collision_in_module>(
                        {}, text(settings.name[modules.settings[module]]), text(generated_name));
                }
            }
            {
                auto const value{declaration};
                switch (value.kind()) {
                    case LanguageKeyword::enum_array:
                        RETURN_IF_ERROR(validate_enum_array(value));

                        break;
                    case LanguageKeyword::enum_: {

                        RETURN_IF_ERROR(validate_enum(value));

                        break;
                    }
                    case LanguageKeyword::record: {

                        RETURN_IF_ERROR(validate_record(value, manifest_.types));

                        break;
                    }
                    case LanguageKeyword::tagged_union:
                        RETURN_IF_ERROR(validate_tagged_union(value));

                        break;
                    case LanguageKeyword::integer_scalar: {

                        RETURN_IF_ERROR(validate_integer_scalar(value));

                        break;
                    }
                    case LanguageKeyword::facade: {

                        RETURN_IF_ERROR(
                            validate_facade(value, modules.settings[module], manifest_.types));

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
            RETURN_IF_ERROR(validate_soa(module, schemas, manifest_.types));
        }
        return {};
    }

    auto run_integer_domains() -> DiagnosticId {
        using Result = DiagnosticId;

        auto const& registered{manifest_.types.registered};
        std::set<ExternalScalarId> checked;
        for (auto const& [name, type] : manifest_.types.entries) {
            auto const scalar{registered.semantics[registered.index(type)]};
            if (scalar.kind() != ExternalScalarKind::integer || !checked.insert(scalar).second) {
                continue;
            }
            auto const row{registered.integer_index(scalar)};
            RETURN_IF_ERROR(
                validate_integer_domain(registered.integer_signedness[row] != 0,
                                        registered.integer_minimums[row],
                                        registered.integer_maximums[row],
                                        registered.integer_widths[row],
                                        registered.integer_codes[row],
                                        std::format("External integer '{}'", text(name))));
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
                RETURN_IF_ERROR(validate_integer_domain(
                    scalars.signedness[row] != 0,
                    scalars.minimum_value[row],
                    scalars.maximum_value[row],
                    scalars.bit_width[row],
                    scalars.named_codes[row],
                    std::format("Integer scalar '{}'", text(scalars.name[row]))));
            }
        }
        return {};
    }

    auto run() -> DiagnosticId {
        using Result = DiagnosticId;

        auto const& settings{declarations_.module_settings_store};
        auto const& modules{declarations_.normal_modules};
        auto const& settings_modules{declarations_.settings_modules};

        if (manifest_.schema_version != manifest_schema_version) {
            return diagnostics_.add<DiagnosticKind::unsupported_manifest_schema_version_expected>(
                {}, manifest_.schema_version, manifest_schema_version);
        }
        std::set<lispb::StringId> module_names;
        std::set<std::string> output_paths;
        std::map<std::string, DeclarationHandle> generated_names;
        auto const& cpp_types{manifest_.types.cpp_types};
        for (auto const& [name_id, registered] : manifest_.types.entries) {
            auto const name{std::string{cpp_types.strings().view(name_id)}};
            auto const type{
                manifest_.types.registered.cpp_type[manifest_.types.registered.index(registered)]};
            auto const type_spelling{std::string{cpp_types.spelling(type)}};
            auto external_scalar_schema_result{
                external_scalar_schema(diagnostics_, manifest_.types, type_spelling)};
            RETURN_IF_ERROR(external_scalar_schema_result);

            RETURN_IF_ERROR(require_value(name, "Type name"));

            RETURN_IF_ERROR(require_value(type_spelling, std::format("Type '{}' spelling", name)));

            for (auto const dependency : cpp_types.dependencies(type)) {
                RETURN_IF_ERROR(validate_type_dependency(
                    cpp_types, dependency, std::format("Type '{}' dependency", name)));
            }
        }
        for (auto const module : manifest_.modules) {
            module_ = module;
            auto const settings_id{module.kind() == LanguageKeyword::schema_module
                                       ? modules.settings[module]
                                       : settings_modules.settings[module]};
            RETURN_IF_ERROR(validate_settings(settings_id));

            if (!module_names.insert(settings.name[settings_id]).second) {
                return diagnostics_.add<DiagnosticKind::duplicate_module_name>(
                    {}, text(settings.name[settings_id]));
            }
            for (auto const& path :
                 {std::optional{settings.header[settings_id]}, settings.source[settings_id]}) {
                if (path.has_value() && path->value != 0 &&
                    !output_paths.insert(output_path_key(std::filesystem::path{text(*path)}))
                         .second) {
                    return diagnostics_.add<DiagnosticKind::duplicate_generated_output_path>(
                        {}, text(*path));
                }
            }

            switch (module.kind()) {
                case LanguageKeyword::schema_module:
                    RETURN_IF_ERROR(validate_normal_module(module, generated_names));
                    break;
                case LanguageKeyword::settings_module:
                    RETURN_IF_ERROR(validate_settings_module(module, manifest_.types));
                    break;
                default:
                    std::unreachable();
            }
        }
        return {};
    }
  private:
    Diagnostics& diagnostics_;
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
    return Validator{diagnostics, manifest, graph}.run_integer_domains();
}

auto validate_manifest(Diagnostics& diagnostics,
                       Manifest const& manifest,
                       lispb::schema::TypeGraph const& graph) -> ErrorOr<schema::SoaBodies> {
    using Result = ErrorOr<schema::SoaBodies>;
    Validator validator{diagnostics, manifest, graph};
    RETURN_IF_ERROR(validator.run());
    return ok<Result>(std::move(validator.bodies));
}

} // namespace lispb::cpp::detail
