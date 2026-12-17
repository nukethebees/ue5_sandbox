#include "schema_analysis.h"

#include <ioj/expected.h>

#include <lispb/cpp/cpp_types.h>
#include <lispb/cpp/indices.h>
#include <lispb/diagnostics.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/schema.h>
#include <lispb/schema/declarations/child_occurrences.h>
#include <lispb/schema/declarations/declaration_handle.h>
#include <lispb/schema/declarations/declarations.h>
#include <lispb/schema/declarations/external_scalar_id.h>
#include <lispb/schema/declarations/external_scalar_kind.h>
#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/declarations/module_handle.h>
#include <lispb/schema/declarations/packed_integer_value.h>
#include <lispb/schema/declarations/record_schemas.h>
#include <lispb/schema/declarations/registered_types.h>
#include <lispb/schema/declarations/tagged_union_schemas.h>
#include <lispb/schema/declarations/type_registry.h>
#include <lispb/strings.h>
#include <lispb/syntax/evaluator.h>
#include <lispb/syntax/fields.h>
#include <lispb/syntax/forms.h>
#include <lispb/syntax/indices.h>
#include <lispb/syntax/sources.h>
#include <lispb/syntax/tokens.h>
#include <lispb/token_kind.h>

#include <algorithm>
#include <cmath>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <format>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace lispb {
using lispb::Fields;
using lispb::FormId;
using P = lispb::LanguageKeyword;

namespace {
auto bounded_integer(Diagnostics& diagnostics,
                     Sources& sources,
                     Tokens& tokens,
                     Forms& forms,
                     Evaluator& evaluator,
                     FormId const form,
                     std::string_view const purpose,
                     int const minimum,
                     int const maximum) -> ErrorOr<int> {
    using Result = ErrorOr<int>;

    auto value_result{
        evaluator.bounded_integer(diagnostics, sources, tokens, forms, form, purpose)};
    if (!value_result) {
        return ioj::err<Result>(value_result.error());
    }
    auto const value{(*value_result)};
    if (value < minimum || value > maximum) {
        return ioj::err<Result>(diagnostics.add<DiagnosticKind::must_be_in_the_range_got>(
            forms.span(tokens, form), purpose, minimum, maximum, value));
    }

    return ioj::ok<Result>(value);
}
}

auto SchemaAnalyzer::optional_text_id(Diagnostics& diagnostics,
                                      Sources const& sources,
                                      Tokens const& tokens,
                                      Forms const& forms,
                                      lispb::Fields const& fields,
                                      lispb::LanguageKeyword const key)
    -> ErrorOr<std::optional<lispb::StringId>> {
    using Result = ErrorOr<std::optional<lispb::StringId>>;

    auto const value{fields.optional(tokens, forms, key)};
    if (value) {
        auto text_id_result{
            forms.text_id(diagnostics, sources, tokens, *value, to_serialized_string(key))};
        if (!text_id_result) {
            return ioj::err<Result>(text_id_result.error());
        }
        return ioj::ok<Result>(std::optional{(*text_id_result)});
    }
    return ioj::ok<Result>(std::nullopt);
}

auto SchemaAnalyzer::analyze_export_specifier(Diagnostics& diagnostics,
                                              Sources const& sources,
                                              Tokens const& tokens,
                                              Forms const& forms,
                                              lispb::Fields const& fields)
    -> ErrorOr<lispb::StringId> {
    using Result = ErrorOr<lispb::StringId>;

    auto const value{fields.optional(tokens, forms, P::export_specifier)};
    if (!value) {
        return ioj::ok<Result>(lispb::StringId{});
    }

    auto result_result{forms.identifier(diagnostics, sources, tokens, *value, "export specifier")};
    if (!result_result) {
        return ioj::err<Result>(result_result.error());
    }
    auto const result{(*result_result)};
    if (result.value == 0) {
        return ioj::err<Result>(diagnostics.add<DiagnosticKind::export_specifier_cannot_be_empty>(
            forms.token_span(tokens, *value)));
    }

    return ioj::ok<Result>(result);
}

auto SchemaAnalyzer::optional_identifier(Diagnostics& diagnostics,
                                         Sources const& sources,
                                         Tokens const& tokens,
                                         Forms const& forms,
                                         lispb::Fields const& fields,
                                         lispb::LanguageKeyword const key)
    -> ErrorOr<std::optional<lispb::StringId>> {
    using Result = ErrorOr<std::optional<lispb::StringId>>;

    auto const value{fields.optional(tokens, forms, key)};
    if (value) {
        auto identifier_result{
            forms.identifier(diagnostics, sources, tokens, *value, to_serialized_string(key))};
        if (!identifier_result) {
            return ioj::err<Result>(identifier_result.error());
        }
        return ioj::ok<Result>(std::optional{(*identifier_result)});
    }
    return ioj::ok<Result>(std::nullopt);
}

auto SchemaAnalyzer::text_id_list(Diagnostics& diagnostics,
                                  Sources const& sources,
                                  Tokens const& tokens,
                                  Forms const& forms,
                                  lispb::FormId const form,
                                  std::string_view const purpose)
    -> ErrorOr<std::vector<lispb::StringId>> {
    using Result = ErrorOr<std::vector<lispb::StringId>>;

    if (!forms.is_list(tokens, form)) {
        return ioj::err<Result>(diagnostics.add<DiagnosticKind::must_be_a_list>(
            forms.token_span(tokens, form), purpose));
    }

    std::vector<lispb::StringId> result;
    result.reserve(forms.children(form).size());
    for (auto const child : forms.children(form)) {
        auto text_id_result{forms.text_id(diagnostics, sources, tokens, child, purpose)};
        if (!text_id_result) {
            return ioj::err<Result>(text_id_result.error());
        }
        result.push_back((*text_id_result));
    }

    return ioj::ok<Result>(std::move(result));
}

auto SchemaAnalyzer::identifier_list(Diagnostics& diagnostics,
                                     Sources const& sources,
                                     Tokens const& tokens,
                                     Forms const& forms,
                                     lispb::FormId const form,
                                     std::string_view const purpose)
    -> ErrorOr<std::vector<lispb::StringId>> {
    using Result = ErrorOr<std::vector<lispb::StringId>>;

    if (!forms.is_list(tokens, form)) {
        return ioj::err<Result>(diagnostics.add<DiagnosticKind::must_be_a_list>(
            forms.token_span(tokens, form), purpose));
    }

    std::vector<lispb::StringId> result;
    result.reserve(forms.children(form).size());
    for (auto const child : forms.children(form)) {
        auto identifier_result{forms.identifier(diagnostics, sources, tokens, child, purpose)};
        if (!identifier_result) {
            return ioj::err<Result>(identifier_result.error());
        }
        result.push_back((*identifier_result));
    }

    return ioj::ok<Result>(std::move(result));
}

auto SchemaAnalyzer::text_id_list_or(Diagnostics& diagnostics,
                                     Sources const& sources,
                                     Tokens const& tokens,
                                     Forms const& forms,
                                     lispb::Fields const& fields,
                                     lispb::LanguageKeyword const key)
    -> ErrorOr<std::vector<lispb::StringId>> {
    using Result = ErrorOr<std::vector<lispb::StringId>>;

    auto const value{fields.optional(tokens, forms, key)};
    if (value) {
        return text_id_list(diagnostics, sources, tokens, forms, *value, to_serialized_string(key));
    }
    return ioj::ok<Result>(std::vector<lispb::StringId>{});
}

auto SchemaAnalyzer::identifier_list_or(Diagnostics& diagnostics,
                                        Sources const& sources,
                                        Tokens const& tokens,
                                        Forms const& forms,
                                        lispb::Fields const& fields,
                                        lispb::LanguageKeyword const key)
    -> ErrorOr<std::vector<lispb::StringId>> {
    using Result = ErrorOr<std::vector<lispb::StringId>>;

    auto const value{fields.optional(tokens, forms, key)};
    if (value) {
        return identifier_list(
            diagnostics, sources, tokens, forms, *value, to_serialized_string(key));
    }
    return ioj::ok<Result>(std::vector<lispb::StringId>{});
}

auto SchemaAnalyzer::unsigned_integer(Diagnostics& diagnostics,
                                      Sources& sources,
                                      Tokens& tokens,
                                      Forms& forms,
                                      Evaluator& evaluator,
                                      lispb::FormId const form,
                                      std::string_view const purpose) -> ErrorOr<std::uint64_t> {
    using Result = ErrorOr<std::uint64_t>;

    auto value_result{evaluator.integer(diagnostics, sources, tokens, forms, form, purpose)};
    if (!value_result) {
        return ioj::err<Result>(value_result.error());
    }
    auto const value{(*value_result)};
    if (value.negative) {
        return ioj::err<Result>(diagnostics.add<DiagnosticKind::requires_a_nonnegative_integer_got>(
            forms.span(tokens, form), purpose, value.magnitude));
    }
    return ioj::ok<Result>(value.magnitude);
}

auto SchemaAnalyzer::packed_integer(Diagnostics& diagnostics,
                                    Sources& sources,
                                    Tokens& tokens,
                                    Forms& forms,
                                    Evaluator& evaluator,
                                    lispb::FormId const form,
                                    std::string_view const purpose) -> ErrorOr<PackedIntegerValue> {
    using Result = ErrorOr<PackedIntegerValue>;

    auto integer_result{evaluator.integer(diagnostics, sources, tokens, forms, form, purpose)};
    if (!integer_result) {
        return ioj::err<Result>(integer_result.error());
    }
    return ioj::ok<Result>((*integer_result));
}

auto SchemaAnalyzer::optional_text(Diagnostics& diagnostics,
                                   Sources const& sources,
                                   Tokens const& tokens,
                                   Forms const& forms,
                                   lispb::Fields const& fields,
                                   lispb::LanguageKeyword const key)
    -> ErrorOr<std::optional<std::string>> {
    using Result = ErrorOr<std::optional<std::string>>;

    auto const value{fields.optional(tokens, forms, key)};
    if (!value.has_value()) {
        return ioj::ok<Result>(std::nullopt);
    }
    auto text_result{forms.text(diagnostics, sources, tokens, *value, to_serialized_string(key))};
    if (!text_result) {
        return ioj::err<Result>(text_result.error());
    }
    return ioj::ok<Result>(std::optional<std::string>{std::string{(*text_result)}});
}

auto SchemaAnalyzer::cpp_lines_or(Diagnostics& diagnostics,
                                  Sources const& sources,
                                  Tokens const& tokens,
                                  Forms const& forms,
                                  lispb::Fields const& fields,
                                  lispb::LanguageKeyword const key)
    -> ErrorOr<std::vector<lispb::StringId>> {
    using Result = ErrorOr<std::vector<lispb::StringId>>;

    auto const value{fields.optional(tokens, forms, key)};
    if (!value.has_value()) {
        return ioj::ok<Result>(std::vector<lispb::StringId>{});
    }

    if (tokens.kind(forms.token(*value)) != lispb::TokenKind::raw_literal) {
        return text_id_list(diagnostics, sources, tokens, forms, *value, to_serialized_string(key));
    }

    if (tokens.keyword(forms.token(*value)) != LanguageKeyword::cpp) {
        return ioj::err<Result>(diagnostics.add<DiagnosticKind::requires_a_cpp_raw_literal_got>(
            forms.token_span(tokens, *value),
            key,
            tokens.tag(sources.strings(), forms.token(*value))));
    }

    if (tokens.text(sources.strings(), forms.token(*value)).empty()) {
        return ioj::ok<Result>(std::vector<lispb::StringId>{});
    }

    return ioj::ok<Result>(std::vector<lispb::StringId>{tokens.text_id(forms.token(*value))});
}

auto SchemaAnalyzer::boolean_or(Diagnostics& diagnostics,
                                Sources& sources,
                                Tokens& tokens,
                                Forms& forms,
                                Evaluator& evaluator,
                                lispb::Fields const& fields,
                                lispb::LanguageKeyword const key,
                                bool const fallback) -> ErrorOr<bool> {
    using Result = ErrorOr<bool>;

    auto const value{fields.optional(tokens, forms, key)};
    if (value) {
        return evaluator.boolean(
            diagnostics, sources, tokens, forms, *value, to_serialized_string(key));
    }
    return ioj::ok<Result>(fallback);
}

auto SchemaAnalyzer::analyze_type_ref(Diagnostics& diagnostics,
                                      Sources const& sources,
                                      Tokens const& tokens,
                                      Forms const& forms,
                                      Declarations& declarations,
                                      lispb::FormId const form) -> ErrorOr<TypeRefId> {
    using Result = ErrorOr<TypeRefId>;

    auto& records{declarations.type_refs};
    auto const record_id{records.append()};
    auto name_form{form};
    if (forms.is_list(tokens, form)) {
        auto fields_result{
            Fields::make(diagnostics, sources, tokens, forms, form, LanguageKeyword::type_ref, 1)};
        if (!fields_result) {
            return ioj::err<Result>(fields_result.error());
        }
        auto const fields{(*std::move(fields_result))};
        if (auto error{fields.validate(
                diagnostics, sources, tokens, forms, is_schema_type_ref_properties)};
            error.value) {
            return ioj::err<Result>(FailureId::make(error));
        }

        name_form = fields.positional(forms, 0);
        auto optional_text_id_result{
            optional_text_id(diagnostics, sources, tokens, forms, fields, P::suffix)};
        if (!optional_text_id_result) {
            return ioj::err<Result>(optional_text_id_result.error());
        }
        records.suffix[record_id] = (*optional_text_id_result).value_or(StringId{});
        auto optional_text_id_result2{
            optional_text_id(diagnostics, sources, tokens, forms, fields, P::nested)};
        if (!optional_text_id_result2) {
            return ioj::err<Result>(optional_text_id_result2.error());
        }
        records.nested[record_id] = (*optional_text_id_result2);
    }
    auto identifier_result{
        forms.identifier(diagnostics, sources, tokens, name_form, "type reference")};
    if (!identifier_result) {
        return ioj::err<Result>(identifier_result.error());
    }
    records.name[record_id] = (*identifier_result);
    if (auto const* reference{tokens.reference_name(forms.token(name_form))}) {
        records.logical_names.emplace(record_id, *reference);
    }
    return ioj::ok<Result>(record_id);
}

auto SchemaAnalyzer::analyze_initializer(Diagnostics& diagnostics,
                                         Sources& sources,
                                         Tokens& tokens,
                                         Forms& forms,
                                         Evaluator& evaluator,
                                         Declarations& declarations,
                                         lispb::Fields const& fields,
                                         lispb::LanguageKeyword context)
    -> ErrorOr<std::optional<SchemaInitializer>> {
    using Result = ErrorOr<std::optional<SchemaInitializer>>;

    auto const form{fields.optional(tokens, forms, P::default_)};
    if (!form) {
        return ioj::ok<Result>(std::optional<SchemaInitializer>{});
    }
    auto& values{declarations.initializers};
    auto const add = [&](InitializerKind kind, auto& column, auto value) {
        auto const index{static_cast<std::uint32_t>(column.size())};
        column.push_back(value);
        return SchemaInitializer{kind, index, forms.span(tokens, *form)};
    };
    if (tokens.kind(forms.token(*form)) == lispb::TokenKind::raw_literal) {
        auto const tag{context == P::s7 ? LanguageKeyword::s7 : LanguageKeyword::cpp};
        if (tokens.keyword(forms.token(*form)) != tag) {
            return ioj::err<Result>(diagnostics.add<DiagnosticKind::expected_a_initializer>(
                forms.token_span(tokens, *form), tag));
        }
        if (context == P::s7 &&
            tokens.text(sources.strings(), forms.token(*form)).find_first_not_of(" \t\r\n") ==
                std::string_view::npos) {
            return ioj::err<Result>(
                diagnostics.add<DiagnosticKind::expected_a_scheme_default_expression>(
                    forms.token_span(tokens, *form)));
        }
        return ioj::ok<Result>(
            add(InitializerKind::target, values.texts, tokens.text_id(forms.token(*form))));
    }
    auto id_result{evaluator.evaluate(diagnostics, sources, tokens, forms, *form)};
    if (!id_result) {
        return ioj::err<Result>(id_result.error());
    }
    auto const id{(*id_result)};
    switch (id.kind()) {
        case lispb::ValueKind::integer:
            return ioj::ok<Result>(
                add(InitializerKind::integer, values.integers, evaluator.integer(id)));
        case lispb::ValueKind::float32:
            return ioj::ok<Result>(
                add(InitializerKind::float32, values.float32_values, evaluator.float32(id)));
        case lispb::ValueKind::float64:
            return ioj::ok<Result>(
                add(InitializerKind::float64, values.float64_values, evaluator.float64(id)));
        case lispb::ValueKind::string:
            return ioj::ok<Result>(
                add(InitializerKind::string, values.texts, evaluator.string(id)));
        case lispb::ValueKind::boolean:
            return ioj::ok<Result>(
                SchemaInitializer{InitializerKind::boolean,
                                  static_cast<std::uint32_t>(evaluator.boolean(id)),
                                  forms.span(tokens, *form)});
        case lispb::ValueKind::syntax:
            if (context == P::member && forms.is_bare(tokens, evaluator.quoted(id)) &&
                tokens.keyword(forms.token(evaluator.quoted(id))) == P::default_) {
                return ioj::ok<Result>(
                    SchemaInitializer{InitializerKind::type_default, 0, forms.span(tokens, *form)});
            }
            if (context == P::s7) {
                return ioj::err<Result>(
                    diagnostics.add<DiagnosticKind::expected_a_scalar_initializer_or_s7_expression>(
                        forms.token_span(tokens, *form)));
            }
            return ioj::err<Result>(
                diagnostics.add<DiagnosticKind::expected_a_scalar_initializer_or_cpp_expression>(
                    forms.token_span(tokens, *form)));
    }
    std::unreachable();
}
auto SchemaAnalyzer::analyze_parameter(Diagnostics& diagnostics,
                                       Sources& sources,
                                       Tokens& tokens,
                                       Forms& forms,
                                       Evaluator& evaluator,
                                       Declarations& declarations,
                                       lispb::FormId const form) -> ErrorOr<ParameterId> {
    using Result = ErrorOr<ParameterId>;

    auto fields_result{
        Fields::make(diagnostics, sources, tokens, forms, form, LanguageKeyword::parameter, 2)};
    if (!fields_result) {
        return ioj::err<Result>(fields_result.error());
    }
    auto const fields{(*std::move(fields_result))};
    if (auto error{
            fields.validate(diagnostics, sources, tokens, forms, is_schema_parameter_properties)};
        error.value) {
        return ioj::err<Result>(FailureId::make(error));
    }

    auto& records{declarations.parameters};
    auto const record_id{records.append()};
    auto const record_index{records.index(record_id)};
    auto analyze_type_ref_result{analyze_type_ref(
        diagnostics, sources, tokens, forms, declarations, fields.positional(forms, 1))};
    if (!analyze_type_ref_result) {
        return ioj::err<Result>(analyze_type_ref_result.error());
    }
    records.type[record_index] = (*analyze_type_ref_result);
    auto identifier_result{forms.identifier(
        diagnostics, sources, tokens, fields.positional(forms, 0), "parameter name")};
    if (!identifier_result) {
        return ioj::err<Result>(identifier_result.error());
    }
    records.name[record_index] = (*identifier_result);
    auto analyze_initializer_result{analyze_initializer(
        diagnostics, sources, tokens, forms, evaluator, declarations, fields, P::parameter)};
    if (!analyze_initializer_result) {
        return ioj::err<Result>(analyze_initializer_result.error());
    }
    records.default_value[record_index] = (*analyze_initializer_result);
    auto boolean_or_result{
        boolean_or(diagnostics, sources, tokens, forms, evaluator, fields, P::pack)};
    if (!boolean_or_result) {
        return ioj::err<Result>(boolean_or_result.error());
    }
    records.is_pack[record_index] = (*boolean_or_result);
    return ioj::ok<Result>(record_id);
}

auto SchemaAnalyzer::analyze_function(Diagnostics& diagnostics,
                                      Sources& sources,
                                      Tokens& tokens,
                                      Forms& forms,
                                      Evaluator& evaluator,
                                      Declarations& declarations,
                                      lispb::FormId const form,
                                      bool soa_owner) -> ErrorOr<FunctionSchemaId> {
    using Result = ErrorOr<FunctionSchemaId>;

    auto make_result{Fields::make(
        diagnostics, sources, tokens, forms, form, *forms.head_keyword(tokens, form), 2)};
    if (!make_result) {
        return ioj::err<Result>(make_result.error());
    }
    auto const fields{(*std::move(make_result))};
    if (auto error{fields.validate(diagnostics,
                                   sources,
                                   tokens,
                                   forms,
                                   is_schema_function_properties,
                                   is_schema_callable_declarations)};
        error.value) {
        return ioj::err<Result>(FailureId::make(error));
    }

    std::vector<ParameterId> parameters;
    for (auto const declaration : fields.declarations()) {
        auto analyze_parameter_result{analyze_parameter(
            diagnostics, sources, tokens, forms, evaluator, declarations, declaration)};
        if (!analyze_parameter_result) {
            return ioj::err<Result>(analyze_parameter_result.error());
        }
        parameters.push_back((*analyze_parameter_result));
    }

    std::optional<TypeRefId> trailing_return_type;
    if (auto const value{fields.optional(tokens, forms, P::trailing_return_type)}) {
        auto analyze_type_ref_result{
            analyze_type_ref(diagnostics, sources, tokens, forms, declarations, *value)};
        if (!analyze_type_ref_result) {
            return ioj::err<Result>(analyze_type_ref_result.error());
        }
        trailing_return_type = (*analyze_type_ref_result);
    }

    auto is_static_result{
        boolean_or(diagnostics, sources, tokens, forms, evaluator, fields, P::static_)};
    if (!is_static_result) {
        return ioj::err<Result>(is_static_result.error());
    }
    auto const is_static{(*is_static_result)};
    auto boolean_or_result{boolean_or(
        diagnostics,
        sources,
        tokens,
        forms,
        evaluator,
        fields,
        P::const_,
        forms.head_keyword(tokens, form) == LanguageKeyword::view_function && !is_static)};
    if (!boolean_or_result) {
        return ioj::err<Result>(boolean_or_result.error());
    }
    auto const is_const{(*boolean_or_result)};
    if (forms.head_keyword(tokens, form) == LanguageKeyword::view_function && !is_static &&
        !is_const) {
        return ioj::err<Result>(
            diagnostics
                .add<DiagnosticKind::view_function_must_be_const_use_mutable_view_function_for>(
                    forms.token_span(tokens, form)));
    }

    auto body_lines_result{cpp_lines_or(diagnostics, sources, tokens, forms, fields, P::body)};
    if (!body_lines_result) {
        return ioj::err<Result>(body_lines_result.error());
    }
    auto body_lines{(*std::move(body_lines_result))};
    if (fields.optional(tokens, forms, P::body).has_value() && body_lines.empty()) {
        body_lines.emplace_back();
    }

    if (fields.optional(tokens, forms, P::append_columns) && !soa_owner) {
        return ioj::err<Result>(
            diagnostics.add<DiagnosticKind::append_columns_requires_an_owning_soa_function>(
                forms.token_span(tokens, form)));
    }

    auto& records{declarations.functions};
    auto const record_id{records.append()};
    auto const record_index{records.index(record_id)};
    auto identifier_result{forms.identifier(
        diagnostics, sources, tokens, fields.positional(forms, 0), "function name")};
    if (!identifier_result) {
        return ioj::err<Result>(identifier_result.error());
    }
    records.name[record_index] = (*identifier_result);
    auto analyze_type_ref_result2{analyze_type_ref(
        diagnostics, sources, tokens, forms, declarations, fields.positional(forms, 1))};
    if (!analyze_type_ref_result2) {
        return ioj::err<Result>(analyze_type_ref_result2.error());
    }
    records.return_type[record_index] = (*analyze_type_ref_result2);
    records.parameters[record_index] = declarations.range(parameters);
    records.body_lines[record_index] = declarations.range(body_lines);
    if (fields.optional(tokens, forms, P::append_columns)) {
        auto identifier_list_or_result{
            identifier_list_or(diagnostics, sources, tokens, forms, fields, P::append_columns)};
        if (!identifier_list_or_result) {
            return ioj::err<Result>(identifier_list_or_result.error());
        }
        records.append_columns[record_index] =
            declarations.range((*std::move(identifier_list_or_result)));
    }

    auto identifier_list_or_result2{
        identifier_list_or(diagnostics, sources, tokens, forms, fields, P::dependencies)};
    if (!identifier_list_or_result2) {
        return ioj::err<Result>(identifier_list_or_result2.error());
    }
    records.dependencies[record_index] =
        declarations.range((*std::move(identifier_list_or_result2)));
    records.trailing_return_type[record_index] = trailing_return_type;
    records.is_const[record_index] = is_const;
    auto boolean_or_result2{
        boolean_or(diagnostics, sources, tokens, forms, evaluator, fields, P::noexcept_)};
    if (!boolean_or_result2) {
        return ioj::err<Result>(boolean_or_result2.error());
    }
    records.is_noexcept[record_index] = (*boolean_or_result2);
    records.is_static[record_index] = is_static;
    auto boolean_or_result3{
        boolean_or(diagnostics, sources, tokens, forms, evaluator, fields, P::inline_)};
    if (!boolean_or_result3) {
        return ioj::err<Result>(boolean_or_result3.error());
    }
    records.is_inline[record_index] = (*boolean_or_result3);
    auto boolean_or_result4{boolean_or(
        diagnostics, sources, tokens, forms, evaluator, fields, P::definition_in_source)};
    if (!boolean_or_result4) {
        return ioj::err<Result>(boolean_or_result4.error());
    }
    records.definition_in_source[record_index] = (*boolean_or_result4);
    auto optional_text_id_result{
        optional_text_id(diagnostics, sources, tokens, forms, fields, P::template_parameters)};
    if (!optional_text_id_result) {
        return ioj::err<Result>(optional_text_id_result.error());
    }
    records.template_parameters[record_index] = (*optional_text_id_result);
    auto optional_text_id_result2{
        optional_text_id(diagnostics, sources, tokens, forms, fields, P::requires_)};
    if (!optional_text_id_result2) {
        return ioj::err<Result>(optional_text_id_result2.error());
    }
    records.requires_clause[record_index] = (*optional_text_id_result2);
    auto boolean_or_result5{
        boolean_or(diagnostics, sources, tokens, forms, evaluator, fields, P::constexpr_)};
    if (!boolean_or_result5) {
        return ioj::err<Result>(boolean_or_result5.error());
    }
    records.is_constexpr[record_index] = (*boolean_or_result5);
    auto boolean_or_result6{
        boolean_or(diagnostics, sources, tokens, forms, evaluator, fields, P::nodiscard)};
    if (!boolean_or_result6) {
        return ioj::err<Result>(boolean_or_result6.error());
    }
    records.is_nodiscard[record_index] = (*boolean_or_result6);
    return ioj::ok<Result>(record_id);
}

auto SchemaAnalyzer::analyze_column(Diagnostics& diagnostics,
                                    Sources& sources,
                                    Tokens& tokens,
                                    Forms& forms,
                                    Evaluator& evaluator,
                                    Declarations& declarations,
                                    lispb::FormId const form) -> ErrorOr<SoaMemberId> {
    using Result = ErrorOr<SoaMemberId>;

    auto fields_result{
        Fields::make(diagnostics, sources, tokens, forms, form, LanguageKeyword::column, 2)};
    if (!fields_result) {
        return ioj::err<Result>(fields_result.error());
    }
    auto const fields{(*std::move(fields_result))};
    if (auto error{fields.validate(diagnostics,
                                   sources,
                                   tokens,
                                   forms,
                                   is_schema_soa_member_properties,
                                   is_schema_member_declarations)};
        error.value) {
        return ioj::err<Result>(FailureId::make(error));
    }

    std::vector<SoaMaskDimensionId> mask_dimensions;
    if (auto const dimensions{fields.optional(tokens, forms, P::mask_dimensions)}) {
        if (!forms.is_list(tokens, *dimensions)) {
            return ioj::err<Result>(diagnostics.add<DiagnosticKind::mask_dimensions_must_be_a_list>(
                forms.token_span(tokens, *dimensions)));
        }

        for (auto const& dimension : forms.children(*dimensions)) {
            if (!forms.is_list(tokens, dimension) || forms.children(dimension).size() != 2) {
                return ioj::err<Result>(
                    diagnostics
                        .add<DiagnosticKind::
                                 mask_dimension_must_contain_an_index_name_and_extent_expression>(
                            forms.token_span(tokens, dimension)));
            }
            {
                auto& records{declarations.soa_mask_dimensions};
                auto const record_id{records.append()};
                auto const record_index{records.index(record_id)};
                auto identifier_result{forms.identifier(diagnostics,
                                                        sources,
                                                        tokens,
                                                        forms.children(dimension)[0],
                                                        "mask dimension index name")};
                if (!identifier_result) {
                    return ioj::err<Result>(identifier_result.error());
                }
                records.index_name[record_index] = (*identifier_result);
                auto text_id_result{forms.text_id(diagnostics,
                                                  sources,
                                                  tokens,
                                                  forms.children(dimension)[1],
                                                  "mask dimension extent")};
                if (!text_id_result) {
                    return ioj::err<Result>(text_id_result.error());
                }
                records.extent[record_index] = (*text_id_result);
                mask_dimensions.push_back(record_id);
            }
        }
    }

    std::optional<SemanticRelationId> relationship;
    for (auto const declaration : fields.declarations()) {
        if (relationship.has_value()) {
            return ioj::err<Result>(
                diagnostics.add<DiagnosticKind::table_column_may_have_only_one_relationship>(
                    forms.token_span(tokens, declaration)));
        }
        auto analyze_relation_result{
            analyze_relation(diagnostics, sources, tokens, forms, declarations, declaration)};
        if (!analyze_relation_result) {
            return ioj::err<Result>(analyze_relation_result.error());
        }
        relationship = (*analyze_relation_result);
    }

    auto& records{declarations.soa_members};
    auto const record_id{records.append()};
    auto const record_index{records.index(record_id)};
    auto identifier_result2{
        forms.identifier(diagnostics, sources, tokens, fields.positional(forms, 0), "column name")};
    if (!identifier_result2) {
        return ioj::err<Result>(identifier_result2.error());
    }
    records.name[record_index] = (*identifier_result2);
    auto analyze_type_ref_result{analyze_type_ref(
        diagnostics, sources, tokens, forms, declarations, fields.positional(forms, 1))};
    if (!analyze_type_ref_result) {
        return ioj::err<Result>(analyze_type_ref_result.error());
    }
    records.type[record_index] = (*analyze_type_ref_result);
    auto optional_identifier_result{
        optional_identifier(diagnostics, sources, tokens, forms, fields, P::equivalent_member)};
    if (!optional_identifier_result) {
        return ioj::err<Result>(optional_identifier_result.error());
    }
    records.equivalent_member[record_index] = (*optional_identifier_result);
    auto boolean_or_result{
        boolean_or(diagnostics, sources, tokens, forms, evaluator, fields, P::equivalent_accessor)};
    if (!boolean_or_result) {
        return ioj::err<Result>(boolean_or_result.error());
    }
    records.equivalent_accessor[record_index] = (*boolean_or_result);
    auto boolean_or_result2{
        boolean_or(diagnostics, sources, tokens, forms, evaluator, fields, P::mask_field)};
    if (!boolean_or_result2) {
        return ioj::err<Result>(boolean_or_result2.error());
    }
    records.mask_field[record_index] = (*boolean_or_result2);
    records.mask_dimensions[record_index] = declarations.range(mask_dimensions);
    records.relationship[record_index] = relationship;
    return ioj::ok<Result>(record_id);
}

auto SchemaAnalyzer::analyze_soa(Diagnostics& diagnostics,
                                 Sources& sources,
                                 Tokens& tokens,
                                 Forms& forms,
                                 Evaluator& evaluator,
                                 Declarations& declarations,
                                 lispb::FormId const form) -> ErrorOr<DeclarationHandle> {
    using Result = ErrorOr<DeclarationHandle>;

    auto fields_result{
        Fields::make(diagnostics, sources, tokens, forms, form, LanguageKeyword::table, 1)};
    if (!fields_result) {
        return ioj::err<Result>(fields_result.error());
    }
    auto const fields{(*std::move(fields_result))};
    if (auto error{fields.validate(diagnostics,
                                   sources,
                                   tokens,
                                   forms,
                                   is_schema_soa_properties,
                                   is_schema_soa_declarations)};
        error.value) {
        return ioj::err<Result>(FailureId::make(error));
    }

    std::vector<SoaMemberId> members;
    std::vector<FunctionSchemaId> functions;
    std::vector<FunctionSchemaId> const_view_functions;
    std::vector<FunctionSchemaId> mutable_view_functions;
    for (auto const declaration : fields.declarations()) {
        auto const head{forms.head_keyword(tokens, declaration)};
        if (head == LanguageKeyword::column) {
            auto analyze_column_result{analyze_column(
                diagnostics, sources, tokens, forms, evaluator, declarations, declaration)};
            if (!analyze_column_result) {
                return ioj::err<Result>(analyze_column_result.error());
            }
            members.push_back((*analyze_column_result));
        } else if (head == LanguageKeyword::function) {
            auto analyze_function_result{analyze_function(
                diagnostics, sources, tokens, forms, evaluator, declarations, declaration, true)};
            if (!analyze_function_result) {
                return ioj::err<Result>(analyze_function_result.error());
            }
            functions.push_back((*analyze_function_result));
        } else if (head == LanguageKeyword::view_function) {
            auto analyze_function_result2{analyze_function(
                diagnostics, sources, tokens, forms, evaluator, declarations, declaration)};
            if (!analyze_function_result2) {
                return ioj::err<Result>(analyze_function_result2.error());
            }
            const_view_functions.push_back((*analyze_function_result2));
        } else if (head == LanguageKeyword::mutable_view_function) {
            auto analyze_function_result3{analyze_function(
                diagnostics, sources, tokens, forms, evaluator, declarations, declaration)};
            if (!analyze_function_result3) {
                return ioj::err<Result>(analyze_function_result3.error());
            }
            mutable_view_functions.push_back((*analyze_function_result3));
        }
    }

    std::optional<TypeRefId> equivalent_type;
    if (auto const value{fields.optional(tokens, forms, P::equivalent_type)}) {
        auto analyze_type_ref_result{
            analyze_type_ref(diagnostics, sources, tokens, forms, declarations, *value)};
        if (!analyze_type_ref_result) {
            return ioj::err<Result>(analyze_type_ref_result.error());
        }
        equivalent_type = (*analyze_type_ref_result);
    }

    auto& records{declarations.soas};
    auto const record_id{records.append()};
    auto const record_index{records.index(record_id)};
    auto identifier_result{
        forms.identifier(diagnostics, sources, tokens, fields.positional(forms, 0), "struct name")};
    if (!identifier_result) {
        return ioj::err<Result>(identifier_result.error());
    }
    records.name[record_index] = (*identifier_result);
    records.members[record_index] = declarations.range(members);
    auto analyze_export_specifier_result{
        analyze_export_specifier(diagnostics, sources, tokens, forms, fields)};
    if (!analyze_export_specifier_result) {
        return ioj::err<Result>(analyze_export_specifier_result.error());
    }
    records.export_specifier[record_index] = (*analyze_export_specifier_result);
    records.functions[record_index] = declarations.range(functions);
    records.mutable_view_functions[record_index] = declarations.range(mutable_view_functions);
    auto text_id_list_or_result{
        text_id_list_or(diagnostics, sources, tokens, forms, fields, P::using_declarations)};
    if (!text_id_list_or_result) {
        return ioj::err<Result>(text_id_list_or_result.error());
    }
    records.using_declarations[record_index] =
        declarations.range((*std::move(text_id_list_or_result)));
    records.equivalent_type[record_index] = equivalent_type;
    auto optional_text_id_result{
        optional_text_id(diagnostics, sources, tokens, forms, fields, P::equivalent_constructor)};
    if (!optional_text_id_result) {
        return ioj::err<Result>(optional_text_id_result.error());
    }
    records.equivalent_constructor[record_index] = (*optional_text_id_result);
    auto optional_identifier_result{
        optional_identifier(diagnostics, sources, tokens, forms, fields, P::field_mask_name)};
    if (!optional_identifier_result) {
        return ioj::err<Result>(optional_identifier_result.error());
    }
    records.field_mask_name[record_index] = (*optional_identifier_result);
    auto optional_identifier_result2{
        optional_identifier(diagnostics, sources, tokens, forms, fields, P::field_enum_name)};
    if (!optional_identifier_result2) {
        return ioj::err<Result>(optional_identifier_result2.error());
    }
    records.field_enum_name[record_index] = (*optional_identifier_result2);
    records.const_view_functions[record_index] = declarations.range(const_view_functions);
    return ioj::ok<Result>(record_id);
}

auto SchemaAnalyzer::analyze_module_settings(Diagnostics& diagnostics,
                                             Sources const& sources,
                                             Tokens const& tokens,
                                             Forms const& forms,
                                             Declarations& declarations,
                                             lispb::Fields const& fields)
    -> ErrorOr<ModuleSettingsId> {
    using Result = ErrorOr<ModuleSettingsId>;

    auto source_result{optional_text_id(diagnostics, sources, tokens, forms, fields, P::source)};
    if (!source_result) {
        return ioj::err<Result>(source_result.error());
    }
    auto const source{(*source_result)};
    auto& records{declarations.module_settings_store};
    auto const record_id{records.append()};
    auto const record_index{records.index(record_id)};
    auto identifier_result{
        forms.identifier(diagnostics, sources, tokens, fields.positional(forms, 0), "module name")};
    if (!identifier_result) {
        return ioj::err<Result>(identifier_result.error());
    }
    records.name[record_index] = (*identifier_result);
    auto optional_text_id_result{
        optional_text_id(diagnostics, sources, tokens, forms, fields, P::header)};
    if (!optional_text_id_result) {
        return ioj::err<Result>(optional_text_id_result.error());
    }
    records.header[record_index] = (*optional_text_id_result).value_or(StringId{});
    records.source[record_index] = source;
    auto optional_identifier_result{
        optional_identifier(diagnostics, sources, tokens, forms, fields, P::namespace_)};
    if (!optional_identifier_result) {
        return ioj::err<Result>(optional_identifier_result.error());
    }
    records.namespace_name[record_index] = (*optional_identifier_result);
    auto cpp_lines_or_result{cpp_lines_or(diagnostics, sources, tokens, forms, fields, P::prelude)};
    if (!cpp_lines_or_result) {
        return ioj::err<Result>(cpp_lines_or_result.error());
    }
    records.prelude_lines[record_index] = declarations.range((*std::move(cpp_lines_or_result)));
    auto cpp_lines_or_result2{
        cpp_lines_or(diagnostics, sources, tokens, forms, fields, P::epilogue)};
    if (!cpp_lines_or_result2) {
        return ioj::err<Result>(cpp_lines_or_result2.error());
    }
    records.epilogue_lines[record_index] = declarations.range((*std::move(cpp_lines_or_result2)));
    return ioj::ok<Result>(record_id);
}

auto SchemaAnalyzer::analyze_relation(Diagnostics& diagnostics,
                                      Sources const& sources,
                                      Tokens const& tokens,
                                      Forms const& forms,
                                      Declarations& declarations,
                                      lispb::FormId const form) -> ErrorOr<SemanticRelationId> {
    using Result = ErrorOr<SemanticRelationId>;

    auto relation_result{
        Fields::make(diagnostics, sources, tokens, forms, form, LanguageKeyword::relation, 2)};
    if (!relation_result) {
        return ioj::err<Result>(relation_result.error());
    }
    auto const relation{(*std::move(relation_result))};
    if (auto error{
            relation.validate(diagnostics, sources, tokens, forms, is_schema_relation_properties)};
        error.value) {
        return ioj::err<Result>(FailureId::make(error));
    }

    auto const unit{relation.optional(tokens, forms, P::unit)};
    auto& records{declarations.semantic_relations};
    auto const record_id{records.append()};
    auto const record_index{records.index(record_id)};
    auto keyword_result{forms.keyword(diagnostics,
                                      sources,
                                      tokens,
                                      relation.positional(forms, 0),
                                      "semantic relationship kind",
                                      is_schema_relation)};
    if (!keyword_result) {
        return ioj::err<Result>(keyword_result.error());
    }
    records.kind[record_index] = (*keyword_result);
    auto analyze_type_ref_result{analyze_type_ref(
        diagnostics, sources, tokens, forms, declarations, relation.positional(forms, 1))};
    if (!analyze_type_ref_result) {
        return ioj::err<Result>(analyze_type_ref_result.error());
    }
    records.target[record_index] = (*analyze_type_ref_result);
    if (!unit.has_value()) {
        records.unit[record_index] = std::nullopt;
    } else {
        auto keyword_result2{forms.keyword(diagnostics,
                                           sources,
                                           tokens,
                                           *unit,
                                           "semantic relation unit",
                                           is_schema_relation_unit)};
        if (!keyword_result2) {
            return ioj::err<Result>(keyword_result2.error());
        }
        records.unit[record_index] = std::optional{(*keyword_result2)};
    }
    return ioj::ok<Result>(record_id);
}

auto SchemaAnalyzer::analyze_projections(Diagnostics& diagnostics,
                                         Sources& sources,
                                         Tokens& tokens,
                                         Forms& forms,
                                         Evaluator& evaluator,
                                         Declarations& declarations,
                                         lispb::Fields const& owner,
                                         DeclarationHandle declaration) -> ErrorOr<bool> {
    using Result = ErrorOr<bool>;

    auto const kind{declaration.kind()};
    bool result{};
    bool seen{};
    for (auto const form : owner.declarations()) {
        if (!forms.is_list(tokens, form) ||
            forms.head_keyword(tokens, form) != LanguageKeyword::projections) {
            continue;
        }

        if (seen) {
            return ioj::err<Result>(
                diagnostics.add<DiagnosticKind::only_one_projections_form_is_permitted>(
                    forms.token_span(tokens, form)));
        }
        seen = true;
        auto projections_result{Fields::make(
            diagnostics, sources, tokens, forms, form, LanguageKeyword::projections, 0)};
        if (!projections_result) {
            return ioj::err<Result>(projections_result.error());
        }
        auto const projections{(*std::move(projections_result))};
        if (auto error{projections.validate(
                diagnostics, sources, tokens, forms, nullptr, is_schema_projections_declarations)};
            error.value) {
            return ioj::err<Result>(FailureId::make(error));
        }

        for (auto const projection : projections.declarations()) {
            if (forms.head_keyword(tokens, projection) == LanguageKeyword::s7) {
                if (kind != LanguageKeyword::record && kind != LanguageKeyword::enum_array) {
                    return ioj::err<Result>(
                        diagnostics.add<
                            DiagnosticKind::s7_projection_is_not_supported_on_this_declaration>(
                            forms.token_span(tokens, projection)));
                }
                auto& slot{kind == LanguageKeyword::record
                               ? declarations.records.s7_projection[declaration]
                               : declarations.enum_arrays.s7_projection[declaration]};
                if (slot) {
                    return ioj::err<Result>(
                        diagnostics.add<DiagnosticKind::only_one_s7_projection_is_permitted>(
                            forms.token_span(tokens, projection)));
                }

                auto fields_result{Fields::make(
                    diagnostics, sources, tokens, forms, projection, LanguageKeyword::s7, 0)};
                if (!fields_result) {
                    return ioj::err<Result>(fields_result.error());
                }
                auto const fields{(*std::move(fields_result))};
                if (auto error{fields.validate(diagnostics,
                                               sources,
                                               tokens,
                                               forms,
                                               kind == LanguageKeyword::enum_array
                                                   ? is_schema_s7_array_properties
                                                   : is_schema_s7_projection_properties)};
                    error.value) {
                    return ioj::err<Result>(FailureId::make(error));
                }

                auto& s7{slot.emplace()};
                auto required_result{fields.required(diagnostics, sources, tokens, forms, P::tag)};
                if (!required_result) {
                    return ioj::err<Result>(required_result.error());
                }
                auto text_id_result{forms.text_id(
                    diagnostics, sources, tokens, (*required_result), "S7 record tag")};
                if (!text_id_result) {
                    return ioj::err<Result>(text_id_result.error());
                }
                s7.tag = (*text_id_result);
                if (kind == LanguageKeyword::enum_array) {
                    continue;
                }

                auto boolean_or_result{boolean_or(
                    diagnostics, sources, tokens, forms, evaluator, fields, P::positional)};
                if (!boolean_or_result) {
                    return ioj::err<Result>(boolean_or_result.error());
                }
                s7.positional = (*boolean_or_result);
                auto boolean_or_result2{boolean_or(
                    diagnostics, sources, tokens, forms, evaluator, fields, P::constructor, true)};
                if (!boolean_or_result2) {
                    return ioj::err<Result>(boolean_or_result2.error());
                }
                s7.constructor = (*boolean_or_result2);
                auto text_id_list_or_result{text_id_list_or(
                    diagnostics, sources, tokens, forms, fields, P::reader_includes)};
                if (!text_id_list_or_result) {
                    return ioj::err<Result>(text_id_list_or_result.error());
                }
                s7.reader_includes = declarations.range((*std::move(text_id_list_or_result)));
                continue;
            }

            if (result) {
                return ioj::err<Result>(
                    diagnostics.add<DiagnosticKind::only_one_cpp_projection_is_permitted>(
                        forms.token_span(tokens, projection)));
            }

            auto cpp_result{Fields::make(
                diagnostics, sources, tokens, forms, projection, LanguageKeyword::cpp, 0)};
            if (!cpp_result) {
                return ioj::err<Result>(cpp_result.error());
            }
            auto const cpp{(*std::move(cpp_result))};
            if (auto error{cpp.validate(diagnostics, sources, tokens, forms, nullptr)};
                error.value) {
                return ioj::err<Result>(FailureId::make(error));
            }

            result = true;
        }
    }

    return ioj::ok<Result>(result);
}

auto SchemaAnalyzer::analyze_enumerator(Diagnostics& diagnostics,
                                        Sources& sources,
                                        Tokens& tokens,
                                        Forms& forms,
                                        Evaluator& evaluator,
                                        Declarations& declarations,
                                        Fields const& value) -> ErrorOr<EnumeratorId> {
    using Result = ErrorOr<EnumeratorId>;

    if (auto error{
            value.validate(diagnostics, sources, tokens, forms, is_schema_enumerator_properties)};
        error.value) {
        return ioj::err<Result>(FailureId::make(error));
    }

    auto& records{declarations.enumerators};
    auto const id{records.append()};
    auto identifier_result{forms.identifier(
        diagnostics, sources, tokens, value.positional(forms, 0), "enumerator name")};
    if (!identifier_result) {
        return ioj::err<Result>(identifier_result.error());
    }
    records.name[id] = (*identifier_result);
    if (auto const operand{value.optional(tokens, forms, P::value)}) {
        auto integer_result{
            evaluator.integer(diagnostics, sources, tokens, forms, *operand, "enum value")};
        if (!integer_result) {
            return ioj::err<Result>(integer_result.error());
        }
        records.initializer[id] = (*integer_result);
    }
    auto optional_text_id_result{
        optional_text_id(diagnostics, sources, tokens, forms, value, P::display_name)};
    if (!optional_text_id_result) {
        return ioj::err<Result>(optional_text_id_result.error());
    }
    records.display_name[id] = (*optional_text_id_result);
    auto optional_text_id_result2{
        optional_text_id(diagnostics, sources, tokens, forms, value, P::serialized_name)};
    if (!optional_text_id_result2) {
        return ioj::err<Result>(optional_text_id_result2.error());
    }
    records.serialized_name[id] = (*optional_text_id_result2);
    auto boolean_or_result{
        boolean_or(diagnostics, sources, tokens, forms, evaluator, value, P::sentinel)};
    if (!boolean_or_result) {
        return ioj::err<Result>(boolean_or_result.error());
    }
    records.sentinel[id] = (*boolean_or_result);
    auto identifier_list_or_result{
        identifier_list_or(diagnostics, sources, tokens, forms, value, P::groups)};
    if (!identifier_list_or_result) {
        return ioj::err<Result>(identifier_list_or_result.error());
    }
    records.groups[id] = declarations.range((*std::move(identifier_list_or_result)));
    return ioj::ok<Result>(id);
}

auto SchemaAnalyzer::analyze_enum_array(Diagnostics& diagnostics,
                                        Sources& sources,
                                        Tokens& tokens,
                                        Forms& forms,
                                        Evaluator& evaluator,
                                        Declarations& declarations,
                                        FormId const form) -> ErrorOr<DeclarationHandle> {
    using Result = ErrorOr<DeclarationHandle>;

    auto fields_result{
        Fields::make(diagnostics, sources, tokens, forms, form, LanguageKeyword::enum_array, 1)};
    if (!fields_result) {
        return ioj::err<Result>(fields_result.error());
    }
    auto const fields{(*std::move(fields_result))};
    if (auto error{fields.validate(diagnostics,
                                   sources,
                                   tokens,
                                   forms,
                                   is_schema_enum_array_properties,
                                   is_schema_enum_array_declarations)};
        error.value) {
        return ioj::err<Result>(FailureId::make(error));
    }

    auto& arrays{declarations.enum_arrays};
    auto const id{arrays.append()};
    auto identifier_result{forms.identifier(
        diagnostics, sources, tokens, fields.positional(forms, 0), "enum-array name")};
    if (!identifier_result) {
        return ioj::err<Result>(identifier_result.error());
    }
    arrays.name[id] = (*identifier_result);
    auto analyze_projections_result{analyze_projections(
        diagnostics, sources, tokens, forms, evaluator, declarations, fields, id)};
    if (!analyze_projections_result) {
        return ioj::err<Result>(analyze_projections_result.error());
    }
    arrays.cpp_projection[id] = (*analyze_projections_result);
    auto required_result{fields.required(diagnostics, sources, tokens, forms, P::index)};
    if (!required_result) {
        return ioj::err<Result>(required_result.error());
    }
    auto analyze_type_ref_result{
        analyze_type_ref(diagnostics, sources, tokens, forms, declarations, (*required_result))};
    if (!analyze_type_ref_result) {
        return ioj::err<Result>(analyze_type_ref_result.error());
    }
    arrays.index_type[id] = (*analyze_type_ref_result);
    auto required_result2{fields.required(diagnostics, sources, tokens, forms, P::value)};
    if (!required_result2) {
        return ioj::err<Result>(required_result2.error());
    }
    auto analyze_type_ref_result2{
        analyze_type_ref(diagnostics, sources, tokens, forms, declarations, (*required_result2))};
    if (!analyze_type_ref_result2) {
        return ioj::err<Result>(analyze_type_ref_result2.error());
    }
    arrays.value_type[id] = (*analyze_type_ref_result2);
    return ioj::ok<Result>(id);
}

auto SchemaAnalyzer::analyze_enum(Diagnostics& diagnostics,
                                  Sources& sources,
                                  Tokens& tokens,
                                  Forms& forms,
                                  Evaluator& evaluator,
                                  Declarations& declarations,
                                  lispb::FormId const form,
                                  std::vector<EnumeratorId> values) -> ErrorOr<DeclarationHandle> {
    using Result = ErrorOr<DeclarationHandle>;

    auto make_result{Fields::make(
        diagnostics, sources, tokens, forms, form, *forms.head_keyword(tokens, form), 1)};
    if (!make_result) {
        return ioj::err<Result>(make_result.error());
    }
    auto const fields{(*std::move(make_result))};
    if (auto error{fields.validate(diagnostics,
                                   sources,
                                   tokens,
                                   forms,
                                   is_schema_enum_properties,
                                   is_schema_enum_declarations)};
        error.value) {
        return ioj::err<Result>(FailureId::make(error));
    }

    for (auto const declaration : fields.declarations()) {
        if (forms.head_keyword(tokens, declaration) == LanguageKeyword::value) {
            auto value_result{Fields::make(
                diagnostics, sources, tokens, forms, declaration, LanguageKeyword::value, 1)};
            if (!value_result) {
                return ioj::err<Result>(value_result.error());
            }
            auto const value{(*std::move(value_result))};
            auto analyze_enumerator_result{analyze_enumerator(
                diagnostics, sources, tokens, forms, evaluator, declarations, value)};
            if (!analyze_enumerator_result) {
                return ioj::err<Result>(analyze_enumerator_result.error());
            }
            values.push_back((*analyze_enumerator_result));
        }
    }

    std::vector<lispb::LanguageKeyword> helpers;
    if (auto const list{fields.optional(tokens, forms, P::helpers)}) {
        if (!forms.is_list(tokens, *list)) {
            return ioj::err<Result>(diagnostics.add<DiagnosticKind::helpers_must_be_a_list>(
                forms.token_span(tokens, *list)));
        }

        for (auto const& child : forms.children(*list)) {
            auto keyword_result{forms.keyword(
                diagnostics, sources, tokens, child, "enum helper", is_schema_enum_helper)};
            if (!keyword_result) {
                return ioj::err<Result>(keyword_result.error());
            }
            helpers.push_back((*keyword_result));
        }
    }

    std::optional<std::uint8_t> bit_width;
    if (auto const value{fields.optional(tokens, forms, P::bit_width)}) {
        auto parsed_result{unsigned_integer(
            diagnostics, sources, tokens, forms, evaluator, *value, "enum bit width")};
        if (!parsed_result) {
            return ioj::err<Result>(parsed_result.error());
        }
        auto const parsed{(*parsed_result)};
        if (parsed == 0 || parsed > 64) {
            return ioj::err<Result>(
                diagnostics.add<DiagnosticKind::enum_bit_width_must_be_between_1_and_64_bits>(
                    forms.token_span(tokens, *value)));
        }

        bit_width = static_cast<std::uint8_t>(parsed);
    }

    auto& records{declarations.enums};
    auto const record_id{records.append()};
    auto const record_index{records.index(record_id)};
    auto identifier_result{
        forms.identifier(diagnostics, sources, tokens, fields.positional(forms, 0), "enum name")};
    if (!identifier_result) {
        return ioj::err<Result>(identifier_result.error());
    }
    records.name[record_index] = (*identifier_result);
    auto optional_text_id_result{
        optional_text_id(diagnostics, sources, tokens, forms, fields, P::description)};
    if (!optional_text_id_result) {
        return ioj::err<Result>(optional_text_id_result.error());
    }
    records.description[record_index] = (*optional_text_id_result);
    if (auto const description{fields.optional(tokens, forms, P::description)}) {
        auto text_result{
            forms.text(diagnostics, sources, tokens, *description, "enum description")};
        if (!text_result) {
            return ioj::err<Result>(text_result.error());
        }
        auto const text{(*text_result)};
        if (text.find_first_of("\r\n") != std::string_view::npos || text.ends_with('\\')) {
            return ioj::err<Result>(
                diagnostics.add<DiagnosticKind::enum_description_must_fit_on_one_comment_line>(
                    forms.token_span(tokens, fields.positional(forms, 0))));
        }
    }

    records.values[record_index] = declarations.range(values);
    auto identifier_list_or_result{
        identifier_list_or(diagnostics, sources, tokens, forms, fields, P::contiguous_groups)};
    if (!identifier_list_or_result) {
        return ioj::err<Result>(identifier_list_or_result.error());
    }
    records.contiguous_groups[record_index] =
        declarations.range((*std::move(identifier_list_or_result)));
    auto optional_identifier_result{
        optional_identifier(diagnostics, sources, tokens, forms, fields, P::count)};
    if (!optional_identifier_result) {
        return ioj::err<Result>(optional_identifier_result.error());
    }
    records.count[record_index] = (*optional_identifier_result);
    auto analyze_projections_result{analyze_projections(
        diagnostics, sources, tokens, forms, evaluator, declarations, fields, record_id)};
    if (!analyze_projections_result) {
        return ioj::err<Result>(analyze_projections_result.error());
    }
    records.cpp_projection[record_index] = (*analyze_projections_result);
    records.bit_width[record_index] = bit_width;
    records.signedness[record_index] = schema::EnumSignedness::unspecified;
    if (auto const signedness{fields.optional(tokens, forms, P::signed_)}) {
        auto boolean_result{
            evaluator.boolean(diagnostics, sources, tokens, forms, *signedness, "signed")};
        if (!boolean_result) {
            return ioj::err<Result>(boolean_result.error());
        }
        records.signedness[record_index] =
            (*boolean_result) ? schema::EnumSignedness::signed_ : schema::EnumSignedness::unsigned_;
    }

    auto boolean_or_result{
        boolean_or(diagnostics, sources, tokens, forms, evaluator, fields, P::enum_array)};
    if (!boolean_or_result) {
        return ioj::err<Result>(boolean_or_result.error());
    }
    records.enum_array[record_index] = (*boolean_or_result);
    records.helpers[record_index] = declarations.range(helpers);
    return ioj::ok<Result>(record_id);
}

auto SchemaAnalyzer::analyze_facade_target_storage(Diagnostics& diagnostics,
                                                   Sources const& sources,
                                                   Tokens const& tokens,
                                                   Forms const& forms,
                                                   lispb::FormId const form) -> ErrorOr<bool> {
    using Result = ErrorOr<bool>;

    auto value_result{forms.text(diagnostics, sources, tokens, form, "facade target storage")};
    if (!value_result) {
        return ioj::err<Result>(value_result.error());
    }
    auto const value{std::string{(*value_result)}};
    if (tokens.keyword(forms.token(form)) == LanguageKeyword::pointer) {
        return ioj::ok<Result>(false);
    }

    if (tokens.keyword(forms.token(form)) == LanguageKeyword::reference) {
        return ioj::ok<Result>(true);
    }

    return ioj::err<Result>(diagnostics.add<DiagnosticKind::expected_pointer_or_reference_got>(
        forms.token_span(tokens, form), value));
}

auto SchemaAnalyzer::analyze_facade_access(Diagnostics& diagnostics,
                                           Sources const& sources,
                                           Tokens const& tokens,
                                           Forms const& forms,
                                           lispb::Fields const& fields,
                                           lispb::LanguageKeyword const key,
                                           lispb::LanguageKeyword const fallback)
    -> ErrorOr<lispb::LanguageKeyword> {
    using Result = ErrorOr<lispb::LanguageKeyword>;

    auto const form{fields.optional(tokens, forms, key)};
    if (form) {
        auto keyword_result{forms.keyword(
            diagnostics, sources, tokens, *form, to_serialized_string(key), is_cpp_access)};
        if (!keyword_result) {
            return ioj::err<Result>(keyword_result.error());
        }
        return ioj::ok<Result>((*keyword_result));
    }
    return ioj::ok<Result>(fallback);
}

auto SchemaAnalyzer::analyze_facade_method(Diagnostics& diagnostics,
                                           Sources& sources,
                                           Tokens& tokens,
                                           Forms& forms,
                                           Evaluator& evaluator,
                                           Declarations& declarations,
                                           lispb::FormId const form,
                                           std::optional<lispb::LanguageKeyword> const access)
    -> ErrorOr<FacadeMethodId> {
    using Result = ErrorOr<FacadeMethodId>;

    auto method_result{
        Fields::make(diagnostics, sources, tokens, forms, form, LanguageKeyword::method, 2)};
    if (!method_result) {
        return ioj::err<Result>(method_result.error());
    }
    auto const method{(*std::move(method_result))};
    if (auto error{method.validate(diagnostics,
                                   sources,
                                   tokens,
                                   forms,
                                   is_schema_facade_method_properties,
                                   is_schema_callable_declarations)};
        error.value) {
        return ioj::err<Result>(FailureId::make(error));
    }

    std::vector<ParameterId> parameters;
    for (auto const parameter : method.declarations()) {
        auto analyze_parameter_result{analyze_parameter(
            diagnostics, sources, tokens, forms, evaluator, declarations, parameter)};
        if (!analyze_parameter_result) {
            return ioj::err<Result>(analyze_parameter_result.error());
        }
        parameters.push_back((*analyze_parameter_result));
    }

    auto& records{declarations.facade_methods};
    auto const id{records.append()};
    auto identifier_result{forms.identifier(
        diagnostics, sources, tokens, method.positional(forms, 0), "facade method name")};
    if (!identifier_result) {
        return ioj::err<Result>(identifier_result.error());
    }
    records.name[id] = (*identifier_result);
    auto analyze_type_ref_result{analyze_type_ref(
        diagnostics, sources, tokens, forms, declarations, method.positional(forms, 1))};
    if (!analyze_type_ref_result) {
        return ioj::err<Result>(analyze_type_ref_result.error());
    }
    records.return_type[id] = (*analyze_type_ref_result);
    records.parameters[id] = declarations.range(parameters);
    auto boolean_or_result{
        boolean_or(diagnostics, sources, tokens, forms, evaluator, method, P::const_)};
    if (!boolean_or_result) {
        return ioj::err<Result>(boolean_or_result.error());
    }
    records.is_const[id] = (*boolean_or_result);
    auto boolean_or_result2{
        boolean_or(diagnostics, sources, tokens, forms, evaluator, method, P::noexcept_)};
    if (!boolean_or_result2) {
        return ioj::err<Result>(boolean_or_result2.error());
    }
    records.is_noexcept[id] = (*boolean_or_result2);
    auto optional_identifier_result{
        optional_identifier(diagnostics, sources, tokens, forms, method, P::target_name)};
    if (!optional_identifier_result) {
        return ioj::err<Result>(optional_identifier_result.error());
    }
    records.target_name[id] = (*optional_identifier_result);
    records.access[id] = access;
    return ioj::ok<Result>(id);
}

auto SchemaAnalyzer::analyze_facade_friend_kind(Diagnostics& diagnostics,
                                                Sources const& sources,
                                                Tokens const& tokens,
                                                Forms const& forms,
                                                lispb::Fields const& fields)
    -> ErrorOr<lispb::LanguageKeyword> {
    using Result = ErrorOr<lispb::LanguageKeyword>;

    auto const form{fields.optional(tokens, forms, P::friend_kind)};
    if (!form) {
        return ioj::ok<Result>(lispb::LanguageKeyword::class_);
    }

    auto keyword_result{
        forms.keyword(diagnostics, sources, tokens, *form, "friend kind", is_cpp_record_kind)};
    if (!keyword_result) {
        return ioj::err<Result>(keyword_result.error());
    }
    return ioj::ok<Result>((*keyword_result));
}

auto SchemaAnalyzer::analyze_facade(Diagnostics& diagnostics,
                                    Sources& sources,
                                    Tokens& tokens,
                                    Forms& forms,
                                    Evaluator& evaluator,
                                    Declarations& declarations,
                                    lispb::FormId const form) -> ErrorOr<DeclarationHandle> {
    using Result = ErrorOr<DeclarationHandle>;

    auto fields_result{
        Fields::make(diagnostics, sources, tokens, forms, form, LanguageKeyword::facade, 3)};
    if (!fields_result) {
        return ioj::err<Result>(fields_result.error());
    }
    auto const fields{(*std::move(fields_result))};
    if (auto error{fields.validate(diagnostics,
                                   sources,
                                   tokens,
                                   forms,
                                   is_schema_facade_properties,
                                   is_schema_facade_declarations)};
        error.value) {
        return ioj::err<Result>(FailureId::make(error));
    }

    std::vector<FacadeMethodId> methods;
    for (auto const declaration : fields.declarations()) {
        auto const head{forms.head_keyword(tokens, declaration)};
        if (head == LanguageKeyword::method) {
            auto analyze_facade_method_result{analyze_facade_method(
                diagnostics, sources, tokens, forms, evaluator, declarations, declaration)};
            if (!analyze_facade_method_result) {
                return ioj::err<Result>(analyze_facade_method_result.error());
            }
            methods.push_back((*analyze_facade_method_result));
            continue;
        }

        auto const access{*head};
        auto group_result{Fields::make(diagnostics, sources, tokens, forms, declaration, *head, 0)};
        if (!group_result) {
            return ioj::err<Result>(group_result.error());
        }
        auto const group{(*std::move(group_result))};
        if (auto error{group.validate(diagnostics,
                                      sources,
                                      tokens,
                                      forms,
                                      nullptr,
                                      is_schema_facade_access_section_declarations)};
            error.value) {
            return ioj::err<Result>(FailureId::make(error));
        }

        for (auto const method : group.declarations()) {
            auto analyze_facade_method_result2{analyze_facade_method(
                diagnostics, sources, tokens, forms, evaluator, declarations, method, access)};
            if (!analyze_facade_method_result2) {
                return ioj::err<Result>(analyze_facade_method_result2.error());
            }
            methods.push_back((*analyze_facade_method_result2));
        }
    }

    auto reference_target{false};
    if (auto const value{fields.optional(tokens, forms, P::target_storage)}) {
        auto analyze_facade_target_storage_result{
            analyze_facade_target_storage(diagnostics, sources, tokens, forms, *value)};
        if (!analyze_facade_target_storage_result) {
            return ioj::err<Result>(analyze_facade_target_storage_result.error());
        }
        reference_target = (*analyze_facade_target_storage_result);
    }

    auto& records{declarations.facades};
    auto const record_id{records.append()};
    auto const record_index{records.index(record_id)};
    auto identifier_result{
        forms.identifier(diagnostics, sources, tokens, fields.positional(forms, 0), "facade name")};
    if (!identifier_result) {
        return ioj::err<Result>(identifier_result.error());
    }
    records.name[record_index] = (*identifier_result);
    auto analyze_type_ref_result{analyze_type_ref(
        diagnostics, sources, tokens, forms, declarations, fields.positional(forms, 1))};
    if (!analyze_type_ref_result) {
        return ioj::err<Result>(analyze_type_ref_result.error());
    }
    records.target_type[record_index] = (*analyze_type_ref_result);
    auto identifier_result2{forms.identifier(
        diagnostics, sources, tokens, fields.positional(forms, 2), "facade target member name")};
    if (!identifier_result2) {
        return ioj::err<Result>(identifier_result2.error());
    }
    records.target_member_name[record_index] = (*identifier_result2);
    records.methods[record_index] = declarations.range(methods);
    auto cpp_lines_or_result{
        cpp_lines_or(diagnostics, sources, tokens, forms, fields, P::validation)};
    if (!cpp_lines_or_result) {
        return ioj::err<Result>(cpp_lines_or_result.error());
    }
    records.validation_lines[record_index] = declarations.range((*std::move(cpp_lines_or_result)));
    auto identifier_list_or_result{identifier_list_or(
        diagnostics, sources, tokens, forms, fields, P::validation_dependencies)};
    if (!identifier_list_or_result) {
        return ioj::err<Result>(identifier_list_or_result.error());
    }
    records.validation_dependencies[record_index] =
        declarations.range((*std::move(identifier_list_or_result)));
    auto analyze_export_specifier_result{
        analyze_export_specifier(diagnostics, sources, tokens, forms, fields)};
    if (!analyze_export_specifier_result) {
        return ioj::err<Result>(analyze_export_specifier_result.error());
    }
    records.export_specifier[record_index] = (*analyze_export_specifier_result);
    auto analyze_facade_access_result{analyze_facade_access(diagnostics,
                                                            sources,
                                                            tokens,
                                                            forms,
                                                            fields,
                                                            P::bind_access,
                                                            lispb::LanguageKeyword::public_)};
    if (!analyze_facade_access_result) {
        return ioj::err<Result>(analyze_facade_access_result.error());
    }
    records.bind_access[record_index] = (*analyze_facade_access_result);
    auto analyze_facade_access_result2{analyze_facade_access(diagnostics,
                                                             sources,
                                                             tokens,
                                                             forms,
                                                             fields,
                                                             P::method_access,
                                                             lispb::LanguageKeyword::public_)};
    if (!analyze_facade_access_result2) {
        return ioj::err<Result>(analyze_facade_access_result2.error());
    }
    records.method_access[record_index] = (*analyze_facade_access_result2);
    auto analyze_facade_access_result3{analyze_facade_access(diagnostics,
                                                             sources,
                                                             tokens,
                                                             forms,
                                                             fields,
                                                             P::target_access,
                                                             lispb::LanguageKeyword::private_)};
    if (!analyze_facade_access_result3) {
        return ioj::err<Result>(analyze_facade_access_result3.error());
    }
    records.target_access[record_index] = (*analyze_facade_access_result3);
    auto text_id_list_or_result{
        text_id_list_or(diagnostics, sources, tokens, forms, fields, P::friends)};
    if (!text_id_list_or_result) {
        return ioj::err<Result>(text_id_list_or_result.error());
    }
    records.friends[record_index] = declarations.range((*std::move(text_id_list_or_result)));
    auto analyze_facade_friend_kind_result{
        analyze_facade_friend_kind(diagnostics, sources, tokens, forms, fields)};
    if (!analyze_facade_friend_kind_result) {
        return ioj::err<Result>(analyze_facade_friend_kind_result.error());
    }
    records.friend_kind[record_index] = (*analyze_facade_friend_kind_result);
    auto boolean_or_result{boolean_or(
        diagnostics, sources, tokens, forms, evaluator, fields, P::definitions_in_source)};
    if (!boolean_or_result) {
        return ioj::err<Result>(boolean_or_result.error());
    }
    records.definitions_in_source[record_index] = (*boolean_or_result);
    records.reference_target[record_index] = reference_target;
    return ioj::ok<Result>(record_id);
}

auto SchemaAnalyzer::analyze_control(Diagnostics& diagnostics,
                                     Sources& sources,
                                     Tokens& tokens,
                                     Forms& forms,
                                     Evaluator& evaluator,
                                     Declarations& declarations,
                                     lispb::FormId const form) -> ErrorOr<SettingControlId> {
    using Result = ErrorOr<SettingControlId>;

    auto fields_result{
        Fields::make(diagnostics, sources, tokens, forms, form, LanguageKeyword::control, 1)};
    if (!fields_result) {
        return ioj::err<Result>(fields_result.error());
    }
    auto const fields{(*std::move(fields_result))};
    if (auto error{
            fields.validate(diagnostics, sources, tokens, forms, is_schema_control_properties)};
        error.value) {
        return ioj::err<Result>(FailureId::make(error));
    }

    auto keyword_result{forms.keyword(diagnostics,
                                      sources,
                                      tokens,
                                      fields.positional(forms, 0),
                                      "setting control kind",
                                      is_schema_setting_control)};
    if (!keyword_result) {
        return ioj::err<Result>(keyword_result.error());
    }
    auto const kind{(*keyword_result)};
    auto optional_number = [&](lispb::LanguageKeyword const key) -> ErrorOr<std::optional<double>> {
        using LambdaResult = ErrorOr<std::optional<double>>;

        auto const value{fields.optional(tokens, forms, key)};
        if (!value) {
            return ioj::ok<LambdaResult>(std::nullopt);
        }
        auto const name{to_serialized_string(key)};
        if (kind == lispb::LanguageKeyword::integer_range) {
            auto bounded_integer_result{
                evaluator.bounded_integer(diagnostics, sources, tokens, forms, *value, name)};
            if (!bounded_integer_result) {
                return ioj::err<LambdaResult>(bounded_integer_result.error());
            }
            return ioj::ok<LambdaResult>((*bounded_integer_result));
        }
        auto number_result{evaluator.number(diagnostics, sources, tokens, forms, *value, name)};
        if (!number_result) {
            return ioj::err<LambdaResult>(number_result.error());
        }
        return ioj::ok<LambdaResult>((*number_result));
    };
    auto& records{declarations.setting_controls};
    auto const record_id{records.append()};
    auto const record_index{records.index(record_id)};
    records.kind[record_index] = kind;
    auto optional_text_id_result{
        optional_text_id(diagnostics, sources, tokens, forms, fields, P::options_provider)};
    if (!optional_text_id_result) {
        return ioj::err<Result>(optional_text_id_result.error());
    }
    records.options_provider[record_index] = (*optional_text_id_result);
    auto optional_text_id_result2{
        optional_text_id(diagnostics, sources, tokens, forms, fields, P::availability_provider)};
    if (!optional_text_id_result2) {
        return ioj::err<Result>(optional_text_id_result2.error());
    }
    records.availability_provider[record_index] = (*optional_text_id_result2);
    auto optional_number_result{optional_number(P::min)};
    if (!optional_number_result) {
        return ioj::err<Result>(optional_number_result.error());
    }
    records.minimum[record_index] = (*optional_number_result);
    auto optional_number_result2{optional_number(P::max)};
    if (!optional_number_result2) {
        return ioj::err<Result>(optional_number_result2.error());
    }
    records.maximum[record_index] = (*optional_number_result2);
    auto optional_number_result3{optional_number(P::step)};
    if (!optional_number_result3) {
        return ioj::err<Result>(optional_number_result3.error());
    }
    records.step[record_index] = (*optional_number_result3);
    auto optional_text_id_result3{
        optional_text_id(diagnostics, sources, tokens, forms, fields, P::custom_row)};
    if (!optional_text_id_result3) {
        return ioj::err<Result>(optional_text_id_result3.error());
    }
    records.custom_row[record_index] = (*optional_text_id_result3);
    return ioj::ok<Result>(record_id);
}

auto SchemaAnalyzer::resolve_settings_storage(Diagnostics& diagnostics,
                                              Sources const& sources,
                                              Tokens const& tokens,
                                              Forms const& forms,
                                              Declarations const& declarations,
                                              lispb::FormId form,
                                              StringId storage,
                                              std::optional<StringId> scope)
    -> ErrorOr<ResolvedSettingsStorage> {
    using Result = ErrorOr<ResolvedSettingsStorage>;

    auto const& modules{declarations.normal_modules};
    auto const count{modules.settings.size()};
    for (std::size_t i{}; i < count; ++i) {
        auto const owner{modules.settings[i]};
        if (declarations.module_settings_store.namespace_name[owner] != scope) {
            continue;
        }

        for (auto id : declarations.items(modules.declarations[i])) {
            if (id.kind() == LanguageKeyword::record && declarations.records.name[id] == storage) {
                return ioj::ok<Result>(ResolvedSettingsStorage{id, owner});
            }
        }
    }

    return ioj::err<Result>(
        diagnostics
            .add<DiagnosticKind::declare_the_settings_storage_record_before_the_settings_module>(
                forms.token_span(tokens, form)));
}

auto SchemaAnalyzer::analyze_setting(Diagnostics& diagnostics,
                                     Sources& sources,
                                     Tokens& tokens,
                                     Forms& forms,
                                     Evaluator& evaluator,
                                     Declarations& declarations,
                                     lispb::FormId const form,
                                     DeclarationHandle storage,
                                     std::optional<StringId> scope) -> ErrorOr<SettingId> {
    using Result = ErrorOr<SettingId>;

    auto fields_result{
        Fields::make(diagnostics, sources, tokens, forms, form, LanguageKeyword::setting, 2)};
    if (!fields_result) {
        return ioj::err<Result>(fields_result.error());
    }
    auto const fields{(*std::move(fields_result))};
    if (auto error{fields.validate(diagnostics,
                                   sources,
                                   tokens,
                                   forms,
                                   is_schema_setting_properties,
                                   is_schema_setting_declarations)};
        error.value) {
        return ioj::err<Result>(FailureId::make(error));
    }

    if (fields.declarations().size() != 1) {
        return ioj::err<Result>(
            diagnostics.add<DiagnosticKind::setting_requires_exactly_one_control_declaration>(
                forms.token_span(tokens, form)));
    }

    auto& records{declarations.settings};
    auto const record_id{records.append()};
    auto const record_index{records.index(record_id)};
    auto identifier_result{forms.identifier(
        diagnostics, sources, tokens, fields.positional(forms, 0), "setting name")};
    if (!identifier_result) {
        return ioj::err<Result>(identifier_result.error());
    }
    records.name[record_index] = (*identifier_result);
    auto text_id_result{
        forms.text_id(diagnostics, sources, tokens, fields.positional(forms, 1), "setting label")};
    if (!text_id_result) {
        return ioj::err<Result>(text_id_result.error());
    }
    records.label[record_index] = (*text_id_result);
    auto optional_text_id_result{
        optional_text_id(diagnostics, sources, tokens, forms, fields, P::tooltip)};
    if (!optional_text_id_result) {
        return ioj::err<Result>(optional_text_id_result.error());
    }
    records.tooltip[record_index] = (*optional_text_id_result);
    auto required_result{fields.required(diagnostics, sources, tokens, forms, P::category)};
    if (!required_result) {
        return ioj::err<Result>(required_result.error());
    }
    auto identifier_result2{
        forms.identifier(diagnostics, sources, tokens, (*required_result), "setting category")};
    if (!identifier_result2) {
        return ioj::err<Result>(identifier_result2.error());
    }
    records.category[record_index] = (*identifier_result2);
    auto const groups{declarations.items(declarations.records.members[storage])};
    auto const& children{declarations.child_occurrences};
    auto const group{std::ranges::find(groups,
                                       records.category[record_index],
                                       [&](ChildOccurrenceId id) { return children.name[id]; })};
    if (group == groups.end()) {
        return ioj::err<Result>(
            diagnostics.add<DiagnosticKind::setting_category_has_no_matching_state_record_member>(
                forms.token_span(tokens, form)));
    }

    auto const group_type{declarations.type_refs.unprefixed(children.type[*group])};
    auto category_record_result{resolve_settings_storage(
        diagnostics, sources, tokens, forms, declarations, form, group_type, scope)};
    if (!category_record_result) {
        return ioj::err<Result>(category_record_result.error());
    }
    auto const category_record{(*category_record_result).record};
    std::optional<ChildOccurrenceId> member;
    auto bind = [&](ChildOccurrenceId field,
                    std::optional<StringId> packed_storage) -> DiagnosticId {
        if (children.name[field] != records.name[record_index]) {
            return {};
        }
        if (member) {
            return diagnostics.add<DiagnosticKind::setting_matches_multiple_state_record_members>(
                forms.token_span(tokens, form));
        }
        member = field;
        records.packed_storage[record_index] = packed_storage;
        return {};
    };
    for (auto const field : declarations.items(declarations.records.members[category_record])) {
        if (children.member_visibility[field] == MemberVisibility::inline_members) {
            auto const type{declarations.type_refs.unprefixed(children.type[field])};
            auto nested_result{resolve_settings_storage(
                diagnostics, sources, tokens, forms, declarations, form, type, scope)};
            if (!nested_result) {
                return ioj::err<Result>(nested_result.error());
            }
            auto const nested{(*nested_result).record};
            for (auto const logical : declarations.items(declarations.records.members[nested])) {
                if (auto error{bind(logical, children.name[field])}; error.value) {
                    return ioj::err<Result>(FailureId::make(error));
                }
            }
        } else {
            if (auto error{bind(field, std::nullopt)}; error.value) {
                return ioj::err<Result>(FailureId::make(error));
            }
        }
    }
    if (!member) {
        return ioj::err<Result>(
            diagnostics.add<DiagnosticKind::setting_has_no_matching_state_record_member>(
                forms.token_span(tokens, form)));
    }

    records.value_type[record_index] = children.type[*member];
    if (fields.optional(tokens, forms, P::device).has_value()) {
        auto keyword_result{forms.keyword(diagnostics,
                                          sources,
                                          tokens,
                                          *fields.optional(tokens, forms, P::device),
                                          "setting device",
                                          is_schema_setting_device)};
        if (!keyword_result) {
            return ioj::err<Result>(keyword_result.error());
        }
        records.device[record_index] = (*keyword_result);
    } else {
        records.device[record_index] = lispb::LanguageKeyword::shared;
    }
    auto analyze_control_result{analyze_control(diagnostics,
                                                sources,
                                                tokens,
                                                forms,
                                                evaluator,
                                                declarations,
                                                fields.declarations().front())};
    if (!analyze_control_result) {
        return ioj::err<Result>(analyze_control_result.error());
    }
    records.control[record_index] = (*analyze_control_result);
    return ioj::ok<Result>(record_id);
}

static auto compare_integer_to_float(SignedMagnitude integer, double float_value)
    -> std::strong_ordering {
    if (integer.negative != (float_value < 0)) {
        return (float_value < 0) <=> integer.negative;
    }
    auto const magnitude{std::abs(float_value)};
    auto order{std::strong_ordering::less};
    if (magnitude < 0x1p64) {
        order = integer.magnitude <=> static_cast<std::uint64_t>(magnitude);
        if (order == 0 && std::trunc(magnitude) != magnitude) {
            order = std::strong_ordering::less;
        }
    }
    return integer.negative ? 0 <=> order : order;
}

static auto bound_exceeds(S7Bound minimum, S7Bound maximum) -> bool {
    if (minimum.kind == BoundKind::integer) {
        return maximum.kind == BoundKind::integer
                 ? minimum.integer > maximum.integer
                 : compare_integer_to_float(minimum.integer, maximum.float64) > 0;
    }
    return maximum.kind == BoundKind::float64
             ? minimum.float64 > maximum.float64
             : compare_integer_to_float(maximum.integer, minimum.float64) < 0;
}

auto SchemaAnalyzer::analyze_record_member(Diagnostics& diagnostics,
                                           Sources& sources,
                                           Tokens& tokens,
                                           Forms& forms,
                                           Evaluator& evaluator,
                                           Declarations& declarations,
                                           lispb::FormId const form,
                                           bool packed,
                                           bool projected) -> ErrorOr<ChildOccurrenceId> {
    using Result = ErrorOr<ChildOccurrenceId>;

    auto fields_result{
        Fields::make(diagnostics, sources, tokens, forms, form, LanguageKeyword::member, 2)};
    if (!fields_result) {
        return ioj::err<Result>(fields_result.error());
    }
    auto const fields{(*std::move(fields_result))};
    if (auto error{fields.validate(diagnostics,
                                   sources,
                                   tokens,
                                   forms,
                                   is_schema_record_member_properties,
                                   is_schema_member_declarations)};
        error.value) {
        return ioj::err<Result>(FailureId::make(error));
    }

    auto const count{fields.optional(tokens, forms, P::count)};
    std::optional<SemanticRelationId> relationship;
    std::optional<bool> exclude;
    for (auto const declaration : fields.declarations()) {
        if (forms.head_keyword(tokens, declaration) == P::s7) {
            if (!projected) {
                return ioj::err<Result>(
                    diagnostics.add<DiagnosticKind::member_s7_requires_an_s7_projection>(
                        forms.token_span(tokens, declaration)));
            }
            if (exclude) {
                return ioj::err<Result>(
                    diagnostics.add<DiagnosticKind::only_one_member_s7_form_is_permitted>(
                        forms.token_span(tokens, declaration)));
            }
            auto options_result{
                Fields::make(diagnostics, sources, tokens, forms, declaration, P::s7, 0)};
            if (!options_result) {
                return ioj::err<Result>(options_result.error());
            }
            auto const options{(*std::move(options_result))};
            if (auto error{options.validate(
                    diagnostics, sources, tokens, forms, is_schema_member_s7_properties)};
                error.value) {
                return ioj::err<Result>(FailureId::make(error));
            }

            auto required_result{options.required(diagnostics, sources, tokens, forms, P::exclude)};
            if (!required_result) {
                return ioj::err<Result>(required_result.error());
            }
            auto boolean_result{evaluator.boolean(
                diagnostics, sources, tokens, forms, (*required_result), "exclude")};
            if (!boolean_result) {
                return ioj::err<Result>(boolean_result.error());
            }
            exclude = (*boolean_result);
            continue;
        }
        if (relationship) {
            return ioj::err<Result>(
                diagnostics.add<DiagnosticKind::member_may_have_only_one_relationship>(
                    forms.token_span(tokens, declaration)));
        }
        auto analyze_relation_result{
            analyze_relation(diagnostics, sources, tokens, forms, declarations, declaration)};
        if (!analyze_relation_result) {
            return ioj::err<Result>(analyze_relation_result.error());
        }
        relationship = (*analyze_relation_result);
    }

    auto& records{declarations.child_occurrences};
    auto const record_id{records.append()};
    auto const record_index{records.index(record_id)};
    auto identifier_result{forms.identifier(
        diagnostics, sources, tokens, fields.positional(forms, 0), "record member name")};
    if (!identifier_result) {
        return ioj::err<Result>(identifier_result.error());
    }
    records.name[record_index] = (*identifier_result);
    auto analyze_type_ref_result{analyze_type_ref(
        diagnostics, sources, tokens, forms, declarations, fields.positional(forms, 1))};
    if (!analyze_type_ref_result) {
        return ioj::err<Result>(analyze_type_ref_result.error());
    }
    records.type[record_index] = (*analyze_type_ref_result);
    if (!count.has_value()) {
        records.count[record_index] = std::nullopt;
    } else {
        auto unsigned_integer_result{unsigned_integer(
            diagnostics, sources, tokens, forms, evaluator, *count, "record member count")};
        if (!unsigned_integer_result) {
            return ioj::err<Result>(unsigned_integer_result.error());
        }
        records.count[record_index] = std::optional<std::uint64_t>{(*unsigned_integer_result)};
    }
    records.relationship[record_index] = relationship;
    if (auto const key{fields.optional(tokens, forms, P::enum_accessor)}) {
        if (!forms.is_list(tokens, *key) || forms.children(*key).size() != 2) {
            return ioj::err<Result>(
                diagnostics.add<DiagnosticKind::expected_enum_accessor_enum_enumerator>(
                    forms.token_span(tokens, *key)));
        }

        auto const parts{forms.children(*key)};
        if (forms.is_list(tokens, parts[0]) || !tokens.reference_name(forms.token(parts[0]))) {
            return ioj::err<Result>(
                diagnostics.add<DiagnosticKind::expected_a_lispb_enum_reference>(
                    forms.token_span(tokens, parts[0])));
        }
        auto analyze_type_ref_result2{
            analyze_type_ref(diagnostics, sources, tokens, forms, declarations, parts[0])};
        if (!analyze_type_ref_result2) {
            return ioj::err<Result>(analyze_type_ref_result2.error());
        }
        auto identifier_result2{
            forms.identifier(diagnostics, sources, tokens, parts[1], "accessor enumerator")};
        if (!identifier_result2) {
            return ioj::err<Result>(identifier_result2.error());
        }
        records.enum_accessor[record_index] =
            EnumAccessorKey{(*analyze_type_ref_result2), (*identifier_result2)};
    }
    auto analyze_initializer_result{analyze_initializer(
        diagnostics, sources, tokens, forms, evaluator, declarations, fields, P::member)};
    if (!analyze_initializer_result) {
        return ioj::err<Result>(analyze_initializer_result.error());
    }
    if (packed) {
        if (auto const value{fields.optional(tokens, forms, P::default_)}) {
            auto packed_integer_result{packed_integer(
                diagnostics, sources, tokens, forms, evaluator, *value, "member default")};
            if (!packed_integer_result) {
                return ioj::err<Result>(packed_integer_result.error());
            }
            records.packed_default[record_id] = (*packed_integer_result);
        }
    } else if (auto const value{(*analyze_initializer_result)}) {
        records.initializer[record_id] = *value;
    }

    auto boolean_or_result{
        boolean_or(diagnostics, sources, tokens, forms, evaluator, fields, P::inline_members)};
    if (!boolean_or_result) {
        return ioj::err<Result>(boolean_or_result.error());
    }
    if ((*boolean_or_result)) {
        if (exclude) {
            return ioj::err<Result>(
                diagnostics.add<DiagnosticKind::member_s7_requires_a_named_field>(
                    forms.token_span(tokens, form)));
        }
        records.member_visibility[record_id] = MemberVisibility::inline_members;
    }

    auto& s7{records.s7[record_id]};
    s7.flags.set_exclude(exclude.value_or(false));
    auto boolean_or_result2{
        boolean_or(diagnostics, sources, tokens, forms, evaluator, fields, P::nonzero)};
    if (!boolean_or_result2) {
        return ioj::err<Result>(boolean_or_result2.error());
    }
    s7.flags.set_nonzero((*boolean_or_result2));
    auto boolean_or_result3{
        boolean_or(diagnostics, sources, tokens, forms, evaluator, fields, P::positive)};
    if (!boolean_or_result3) {
        return ioj::err<Result>(boolean_or_result3.error());
    }
    s7.flags.set_positive((*boolean_or_result3));
    auto boolean_or_result4{
        boolean_or(diagnostics, sources, tokens, forms, evaluator, fields, P::nonnegative)};
    if (!boolean_or_result4) {
        return ioj::err<Result>(boolean_or_result4.error());
    }
    s7.flags.set_nonnegative((*boolean_or_result4));
    auto boolean_or_result5{
        boolean_or(diagnostics, sources, tokens, forms, evaluator, fields, P::finite)};
    if (!boolean_or_result5) {
        return ioj::err<Result>(boolean_or_result5.error());
    }
    s7.flags.set_finite((*boolean_or_result5));
    auto boolean_or_result6{
        boolean_or(diagnostics, sources, tokens, forms, evaluator, fields, P::nonempty)};
    if (!boolean_or_result6) {
        return ioj::err<Result>(boolean_or_result6.error());
    }
    s7.flags.set_nonempty((*boolean_or_result6));
    auto bound = [&](lispb::LanguageKeyword key) -> ErrorOr<S7Bound> {
        using LambdaResult = ErrorOr<S7Bound>;

        auto const operand{fields.optional(tokens, forms, key)};
        if (!operand) {
            return ioj::ok<LambdaResult>(S7Bound{});
        }
        auto id_result{evaluator.evaluate(diagnostics, sources, tokens, forms, *operand)};
        if (!id_result) {
            return ioj::err<LambdaResult>(id_result.error());
        }
        auto const id{(*id_result)};
        if (evaluator.is_float(id)) {
            return ioj::ok<LambdaResult>(
                S7Bound{.kind = BoundKind::float64, .float64 = evaluator.float_as_double(id)});
        }
        if (id.kind() != lispb::ValueKind::integer) {
            return ioj::err<LambdaResult>(diagnostics.add<DiagnosticKind::expected_a_numeric_bound>(
                forms.token_span(tokens, *operand)));
        }
        auto const integer{evaluator.integer(id)};
        if (integer.negative && !packed_integer_as_signed(integer)) {
            return ioj::err<LambdaResult>(
                diagnostics.add<DiagnosticKind::s7_integer_bound_is_below_the_signed_64_bit_range>(
                    forms.token_span(tokens, *operand)));
        }
        return ioj::ok<LambdaResult>(S7Bound{.kind = BoundKind::integer, .integer = integer});
    };
    auto bound_result{bound(P::minimum)};
    if (!bound_result) {
        return ioj::err<Result>(bound_result.error());
    }
    s7.minimum = (*bound_result);
    auto bound_result2{bound(P::maximum)};
    if (!bound_result2) {
        return ioj::err<Result>(bound_result2.error());
    }
    s7.maximum = (*bound_result2);
    if (s7.minimum.kind != BoundKind::absent && s7.maximum.kind != BoundKind::absent &&
        bound_exceeds(s7.minimum, s7.maximum)) {
        return ioj::err<Result>(diagnostics.add<DiagnosticKind::s7_field_minimum_exceeds_maximum>(
            forms.token_span(tokens, form)));
    }

    return ioj::ok<Result>(record_id);
}

auto SchemaAnalyzer::analyze_record(Diagnostics& diagnostics,
                                    Sources& sources,
                                    Tokens& tokens,
                                    Forms& forms,
                                    Evaluator& evaluator,
                                    Declarations& declarations,
                                    lispb::FormId const form,
                                    LanguageKeyword const kind) -> ErrorOr<DeclarationHandle> {
    using Result = ErrorOr<DeclarationHandle>;

    auto fields_result{Fields::make(diagnostics, sources, tokens, forms, form, kind, 1)};
    if (!fields_result) {
        return ioj::err<Result>(fields_result.error());
    }
    auto const fields{(*std::move(fields_result))};
    if (auto error{fields.validate(diagnostics,
                                   sources,
                                   tokens,
                                   forms,
                                   is_schema_record_properties,
                                   is_schema_record_declarations)};
        error.value) {
        return ioj::err<Result>(FailureId::make(error));
    }

    auto comparison{lispb::LanguageKeyword::none};
    if (auto const value{fields.optional(tokens, forms, P::comparison)}) {
        auto keyword_result{forms.keyword(
            diagnostics, sources, tokens, *value, "record comparison", is_schema_comparison)};
        if (!keyword_result) {
            return ioj::err<Result>(keyword_result.error());
        }
        comparison = (*keyword_result);
        if (comparison == lispb::LanguageKeyword::none) {
            return ioj::err<Result>(diagnostics.add<DiagnosticKind::expected_equality_or_three_way>(
                forms.token_span(tokens, *value)));
        }
    }

    std::vector<FunctionSchemaId> functions;
    std::vector<ChildOccurrenceId> members;
    std::vector<RecordGroup> groups;
    auto& records{declarations.records};
    auto const record_id{records.append()};
    auto const record_index{records.index(record_id)};
    auto identifier_result{
        forms.identifier(diagnostics, sources, tokens, fields.positional(forms, 0), "record name")};
    if (!identifier_result) {
        return ioj::err<Result>(identifier_result.error());
    }
    records.name[record_index] = (*identifier_result);
    auto analyze_projections_result{analyze_projections(
        diagnostics, sources, tokens, forms, evaluator, declarations, fields, record_id)};
    if (!analyze_projections_result) {
        return ioj::err<Result>(analyze_projections_result.error());
    }
    records.cpp_projection[record_index] = (*analyze_projections_result);
    auto const packed{kind == LanguageKeyword::packed_record};
    records.packed[record_index] = packed;
    auto const projected{records.s7_projection[record_id].has_value()};

    members.reserve(fields.declarations().size());
    for (auto const declaration : fields.declarations()) {
        if (forms.head_keyword(tokens, declaration) == LanguageKeyword::function) {
            auto analyze_function_result{analyze_function(
                diagnostics, sources, tokens, forms, evaluator, declarations, declaration)};
            if (!analyze_function_result) {
                return ioj::err<Result>(analyze_function_result.error());
            }
            functions.push_back((*analyze_function_result));
        } else if (forms.head_keyword(tokens, declaration) == LanguageKeyword::member) {
            auto analyze_record_member_result{analyze_record_member(diagnostics,
                                                                    sources,
                                                                    tokens,
                                                                    forms,
                                                                    evaluator,
                                                                    declarations,
                                                                    declaration,
                                                                    packed,
                                                                    projected)};
            if (!analyze_record_member_result) {
                return ioj::err<Result>(analyze_record_member_result.error());
            }
            members.push_back((*analyze_record_member_result));
        } else if (forms.head_keyword(tokens, declaration) == P::constructor) {
            if (!projected) {
                return ioj::err<Result>(
                    diagnostics.add<DiagnosticKind::constructor_requires_an_s7_projection>(
                        forms.token_span(tokens, declaration)));
            }
            auto& constructor{records.constructor[record_id]};
            if (constructor.mode != ConstructorMode::inferred) {
                return ioj::err<Result>(
                    diagnostics.add<DiagnosticKind::duplicate_record_constructor>(
                        forms.token_span(tokens, declaration)));
            }
            auto const arguments{forms.children(declaration).subspan(1)};
            if (arguments.size() == 1 && forms.is_bare(tokens, arguments.front()) &&
                tokens.keyword(forms.token(arguments.front())) == P::all) {
                constructor.mode = ConstructorMode::all;
                continue;
            }
            std::vector<StringId> names;
            for (auto const argument : arguments) {
                auto name_result{forms.identifier(
                    diagnostics, sources, tokens, argument, "constructor argument")};
                if (!name_result) {
                    return ioj::err<Result>(name_result.error());
                }
                auto const name{(*name_result)};
                if (std::ranges::contains(names, name)) {
                    return ioj::err<Result>(
                        diagnostics.add<DiagnosticKind::duplicate_constructor_argument>(
                            forms.token_span(tokens, argument)));
                }
                names.push_back(name);
            }
            constructor.mode = ConstructorMode::listed;
            constructor.arguments = declarations.range(names);
        } else if (forms.head_keyword(tokens, declaration) == LanguageKeyword::group) {
            auto const parts{forms.children(declaration)};
            if (parts.size() < 3) {
                return ioj::err<Result>(diagnostics.add<DiagnosticKind::expected_group_name_member>(
                    forms.token_span(tokens, declaration)));
            }

            std::vector<StringId> names;
            for (auto const member : parts.subspan(2)) {
                auto identifier_result2{
                    forms.identifier(diagnostics, sources, tokens, member, "record group member")};
                if (!identifier_result2) {
                    return ioj::err<Result>(identifier_result2.error());
                }
                names.push_back((*identifier_result2));
            }
            auto identifier_result3{
                forms.identifier(diagnostics, sources, tokens, parts[1], "record group name")};
            if (!identifier_result3) {
                return ioj::err<Result>(identifier_result3.error());
            }
            groups.push_back({(*identifier_result3), declarations.range(names)});
        }
    }

    records.members[record_index] = declarations.range(members);
    records.groups[record_index] = declarations.range(groups);

    if (auto const bits{fields.optional(tokens, forms, P::bits)}) {
        auto bounded_integer_result{bounded_integer(
            diagnostics, sources, tokens, forms, evaluator, *bits, "record bits", 1, 64)};
        if (!bounded_integer_result) {
            return ioj::err<Result>(bounded_integer_result.error());
        }
        records.bits[record_index] = static_cast<std::uint32_t>((*bounded_integer_result));
    }

    if (auto const invalid{fields.optional(tokens, forms, P::invalid_value)}) {
        auto unsigned_integer_result{unsigned_integer(
            diagnostics, sources, tokens, forms, evaluator, *invalid, "invalid value")};
        if (!unsigned_integer_result) {
            return ioj::err<Result>(unsigned_integer_result.error());
        }
        records.invalid_value[record_index] = (*unsigned_integer_result);
    }

    if (auto const order{fields.optional(tokens, forms, P::bit_order)}) {
        auto keyword_result2{
            forms.keyword(diagnostics, sources, tokens, *order, "bit order", is_schema_bit_order)};
        if (!keyword_result2) {
            return ioj::err<Result>(keyword_result2.error());
        }
        records.bit_order[record_index] = (*keyword_result2);
    }

    auto analyze_export_specifier_result{
        analyze_export_specifier(diagnostics, sources, tokens, forms, fields)};
    if (!analyze_export_specifier_result) {
        return ioj::err<Result>(analyze_export_specifier_result.error());
    }
    records.export_specifier[record_index] = (*analyze_export_specifier_result);
    records.comparison[record_index] = comparison;
    auto optional_identifier_result{
        optional_identifier(diagnostics, sources, tokens, forms, fields, P::constraint_policy)};
    if (!optional_identifier_result) {
        return ioj::err<Result>(optional_identifier_result.error());
    }
    records.constraint_policy[record_index] = (*optional_identifier_result);
    auto boolean_or_result{boolean_or(
        diagnostics, sources, tokens, forms, evaluator, fields, P::generate_member_names)};
    if (!boolean_or_result) {
        return ioj::err<Result>(boolean_or_result.error());
    }
    records.generate_member_names[record_index] = (*boolean_or_result);
    records.functions[record_index] = declarations.range(functions);
    return ioj::ok<Result>(record_id);
}

auto SchemaAnalyzer::analyze_tagged_union(Diagnostics& diagnostics,
                                          Sources& sources,
                                          Tokens& tokens,
                                          Forms& forms,
                                          Evaluator& evaluator,
                                          Declarations& declarations,
                                          FormId const form) -> ErrorOr<DeclarationHandle> {
    using Result = ErrorOr<DeclarationHandle>;

    auto fields_result{
        Fields::make(diagnostics, sources, tokens, forms, form, LanguageKeyword::tagged_union, 1)};
    if (!fields_result) {
        return ioj::err<Result>(fields_result.error());
    }
    auto const fields{(*std::move(fields_result))};
    if (auto error{fields.validate(diagnostics,
                                   sources,
                                   tokens,
                                   forms,
                                   is_schema_tagged_union_properties,
                                   is_schema_tagged_union_declarations)};
        error.value) {
        return ioj::err<Result>(FailureId::make(error));
    }

    auto& unions{declarations.tagged_unions};
    auto const id{unions.append()};
    auto identifier_result{forms.identifier(
        diagnostics, sources, tokens, fields.positional(forms, 0), "tagged union name")};
    if (!identifier_result) {
        return ioj::err<Result>(identifier_result.error());
    }
    unions.name[id] = (*identifier_result);
    auto analyze_projections_result{analyze_projections(
        diagnostics, sources, tokens, forms, evaluator, declarations, fields, id)};
    if (!analyze_projections_result) {
        return ioj::err<Result>(analyze_projections_result.error());
    }
    unions.cpp_projection[id] = (*analyze_projections_result);
    auto analyze_export_specifier_result{
        analyze_export_specifier(diagnostics, sources, tokens, forms, fields)};
    if (!analyze_export_specifier_result) {
        return ioj::err<Result>(analyze_export_specifier_result.error());
    }
    unions.export_specifier[id] = (*analyze_export_specifier_result);
    if (auto const bits{fields.optional(tokens, forms, P::bits)}) {
        auto bounded_integer_result{bounded_integer(
            diagnostics, sources, tokens, forms, evaluator, *bits, "tagged union bits", 1, 64)};
        if (!bounded_integer_result) {
            return ioj::err<Result>(bounded_integer_result.error());
        }
        unions.bits[id] = static_cast<std::uint32_t>((*bounded_integer_result));
    }

    std::optional<FormId> tag_form;
    std::vector<ChildOccurrenceId> cases;
    std::vector<EnumeratorId> values;
    for (auto const declaration : fields.declarations()) {
        auto const head{forms.head_keyword(tokens, declaration)};
        if (head == LanguageKeyword::tag) {
            if (tag_form) {
                return ioj::err<Result>(
                    diagnostics.add<DiagnosticKind::tagged_union_has_more_than_one_tag>(
                        forms.token_span(tokens, declaration)));
            }
            tag_form = declaration;
            continue;
        }
        if (head != LanguageKeyword::case_) {
            continue;
        }

        auto const parts{forms.children(declaration)};
        auto const has_payload{parts.size() > 2 &&
                               tokens.kind(forms.token(parts[2])) != lispb::TokenKind::attribute};
        auto alternative_result{Fields::make(diagnostics,
                                             sources,
                                             tokens,
                                             forms,
                                             declaration,
                                             LanguageKeyword::case_,
                                             has_payload ? 2U : 1U)};
        if (!alternative_result) {
            return ioj::err<Result>(alternative_result.error());
        }
        auto const alternative{(*std::move(alternative_result))};
        auto value_result{analyze_enumerator(
            diagnostics, sources, tokens, forms, evaluator, declarations, alternative)};
        if (!value_result) {
            return ioj::err<Result>(value_result.error());
        }
        auto const value{(*value_result)};
        values.push_back(value);
        auto& children{declarations.child_occurrences};
        auto const child{children.append()};
        children.name[child] = declarations.enumerators.name[value];
        if (has_payload) {
            auto analyze_type_ref_result{analyze_type_ref(diagnostics,
                                                          sources,
                                                          tokens,
                                                          forms,
                                                          declarations,
                                                          alternative.positional(forms, 1))};
            if (!analyze_type_ref_result) {
                return ioj::err<Result>(analyze_type_ref_result.error());
            }
            children.type[child] = (*analyze_type_ref_result);
        }
        cases.push_back(child);
    }

    if (cases.empty()) {
        return ioj::err<Result>(
            diagnostics.add<DiagnosticKind::tagged_union_requires_at_least_one_case>(
                forms.token_span(tokens, form)));
    }
    unions.case_values[id] = declarations.range(values);
    auto& enums{declarations.enums};
    DeclarationHandle tag{};
    if (tag_form) {
        auto analyze_enum_result{analyze_enum(diagnostics,
                                              sources,
                                              tokens,
                                              forms,
                                              evaluator,
                                              declarations,
                                              *tag_form,
                                              std::move(values))};
        if (!analyze_enum_result) {
            return ioj::err<Result>(analyze_enum_result.error());
        }
        tag = (*analyze_enum_result);
    } else {
        tag = enums.append();
        enums.name[tag] = declarations.strings().intern(
            std::format("{}Kind", declarations.strings().view(unions.name[id])));
        enums.values[tag] = declarations.range(values);
    }
    if (unions.cpp_projection[id]) {
        enums.cpp_projection[tag] = true;
    }
    auto const tag_type{declarations.type_refs.append()};
    declarations.type_refs.name[tag_type] = declarations.strings().intern(
        std::format("@{}", declarations.strings().view(enums.name[tag])));
    declarations.type_refs.logical_names.emplace(
        tag_type, ReferenceName{enums.name[tag], {}, enums.name[tag]});
    unions.tag_type[id] = tag_type;
    unions.tag_enum[id] = tag;
    unions.cases[id] = declarations.range(cases);
    return ioj::ok<Result>(id);
}

auto SchemaAnalyzer::analyze_integer_scalar(Diagnostics& diagnostics,
                                            Sources& sources,
                                            Tokens& tokens,
                                            Forms& forms,
                                            Evaluator& evaluator,
                                            Declarations& declarations,
                                            lispb::FormId const form)
    -> ErrorOr<DeclarationHandle> {
    using Result = ErrorOr<DeclarationHandle>;

    auto fields_result{Fields::make(
        diagnostics, sources, tokens, forms, form, LanguageKeyword::integer_scalar, 1)};
    if (!fields_result) {
        return ioj::err<Result>(fields_result.error());
    }
    auto const fields{(*std::move(fields_result))};
    if (auto error{fields.validate(diagnostics,
                                   sources,
                                   tokens,
                                   forms,
                                   is_schema_integer_scalar_properties,
                                   is_schema_integer_scalar_declarations)};
        error.value) {
        return ioj::err<Result>(FailureId::make(error));
    }

    std::optional<std::uint32_t> bit_width;
    if (auto const width{fields.optional(tokens, forms, P::bit_width)}) {
        auto bounded_integer_result{bounded_integer(diagnostics,
                                                    sources,
                                                    tokens,
                                                    forms,
                                                    evaluator,
                                                    *width,
                                                    "integer scalar bit width",
                                                    1,
                                                    64)};
        if (!bounded_integer_result) {
            return ioj::err<Result>(bounded_integer_result.error());
        }
        bit_width = static_cast<std::uint32_t>((*bounded_integer_result));
    }

    std::vector<PackedNamedCodeId> named_codes;
    named_codes.reserve(fields.declarations().size());
    std::optional<SemanticRelationId> relationship;
    for (auto const declaration : fields.declarations()) {
        if (forms.head_keyword(tokens, declaration) == LanguageKeyword::projections) {
            continue;
        }

        if (forms.head_keyword(tokens, declaration) == LanguageKeyword::relation) {
            if (relationship.has_value()) {
                return ioj::err<Result>(
                    diagnostics.add<DiagnosticKind::integer_scalar_may_have_only_one_relationship>(
                        forms.token_span(tokens, declaration)));
            }
            auto analyze_relation_result{
                analyze_relation(diagnostics, sources, tokens, forms, declarations, declaration)};
            if (!analyze_relation_result) {
                return ioj::err<Result>(analyze_relation_result.error());
            }
            relationship = (*analyze_relation_result);
            continue;
        }

        auto code_result{Fields::make(
            diagnostics, sources, tokens, forms, declaration, LanguageKeyword::code, 1)};
        if (!code_result) {
            return ioj::err<Result>(code_result.error());
        }
        auto const code{(*std::move(code_result))};
        if (auto error{code.validate(
                diagnostics, sources, tokens, forms, is_schema_integer_code_properties)};
            error.value) {
            return ioj::err<Result>(FailureId::make(error));
        }

        {
            auto& records{declarations.packed_named_codes};
            auto const record_id{records.append()};
            auto const record_index{records.index(record_id)};
            auto identifier_result{forms.identifier(diagnostics,
                                                    sources,
                                                    tokens,
                                                    code.positional(forms, 0),
                                                    "integer scalar code name")};
            if (!identifier_result) {
                return ioj::err<Result>(identifier_result.error());
            }
            records.name[record_index] = (*identifier_result);
            auto required_result{code.required(diagnostics, sources, tokens, forms, P::value)};
            if (!required_result) {
                return ioj::err<Result>(required_result.error());
            }
            auto packed_integer_result{packed_integer(diagnostics,
                                                      sources,
                                                      tokens,
                                                      forms,
                                                      evaluator,
                                                      (*required_result),
                                                      "integer scalar code value")};
            if (!packed_integer_result) {
                return ioj::err<Result>(packed_integer_result.error());
            }
            records.value[record_index] = (*packed_integer_result);
            auto boolean_or_result{
                boolean_or(diagnostics, sources, tokens, forms, evaluator, code, P::sentinel)};
            if (!boolean_or_result) {
                return ioj::err<Result>(boolean_or_result.error());
            }
            records.sentinel[record_index] = (*boolean_or_result);
            named_codes.push_back(record_id);
        }
    }

    std::vector<lispb::LanguageKeyword> operators;
    if (auto const list{fields.optional(tokens, forms, P::operators)}) {
        if (!forms.is_list(tokens, *list)) {
            return ioj::err<Result>(diagnostics.add<DiagnosticKind::operators_must_be_a_list>(
                forms.token_span(tokens, *list)));
        }
        for (auto const item : forms.children(*list)) {
            auto op_result{forms.keyword(diagnostics,
                                         sources,
                                         tokens,
                                         item,
                                         "integer scalar operator",
                                         is_schema_scalar_operator)};
            if (!op_result) {
                return ioj::err<Result>(op_result.error());
            }
            auto const op{(*op_result)};
            if (std::ranges::contains(operators, op)) {
                return ioj::err<Result>(
                    diagnostics.add<DiagnosticKind::duplicate_integer_scalar_operator>(
                        forms.token_span(tokens, item)));
            }
            operators.push_back(op);
        }
    }

    auto& records{declarations.integer_scalars};
    auto const record_id{records.append()};
    auto const record_index{records.index(record_id)};
    auto identifier_result2{forms.identifier(
        diagnostics, sources, tokens, fields.positional(forms, 0), "integer scalar name")};
    if (!identifier_result2) {
        return ioj::err<Result>(identifier_result2.error());
    }
    records.name[record_index] = (*identifier_result2);
    auto signedness_result{
        boolean_or(diagnostics, sources, tokens, forms, evaluator, fields, P::signed_)};
    if (!signedness_result) {
        return ioj::err<Result>(signedness_result.error());
    }
    auto const signedness{(*signedness_result)};
    records.signedness[record_index] = signedness;
    auto const minimum_form{fields.optional(tokens, forms, P::minimum)};
    auto const maximum_form{fields.optional(tokens, forms, P::maximum)};
    if (!bit_width && (!minimum_form || !maximum_form)) {
        return ioj::err<Result>(
            diagnostics
                .add<DiagnosticKind::integer_scalar_requires_bit_width_or_both_minimum_and_maximum>(
                    forms.token_span(tokens, form)));
    }

    auto const width{bit_width.value_or(64)};
    auto const magnitude_bits{width - (signedness ? 1U : 0U)};
    auto const maximum{magnitude_bits == 64 ? std::numeric_limits<std::uint64_t>::max()
                                            : (std::uint64_t{1} << magnitude_bits) - 1};
    if (minimum_form) {
        auto packed_integer_result2{packed_integer(diagnostics,
                                                   sources,
                                                   tokens,
                                                   forms,
                                                   evaluator,
                                                   *minimum_form,
                                                   "integer scalar minimum")};
        if (!packed_integer_result2) {
            return ioj::err<Result>(packed_integer_result2.error());
        }
        records.minimum_value[record_index] = (*packed_integer_result2);
    } else {
        records.minimum_value[record_index] = PackedIntegerValue::from_parts(
            signedness, signedness ? std::uint64_t{1} << magnitude_bits : 0);
    }
    if (maximum_form) {
        auto packed_integer_result3{packed_integer(diagnostics,
                                                   sources,
                                                   tokens,
                                                   forms,
                                                   evaluator,
                                                   *maximum_form,
                                                   "integer scalar maximum")};
        if (!packed_integer_result3) {
            return ioj::err<Result>(packed_integer_result3.error());
        }
        records.maximum_value[record_index] = (*packed_integer_result3);
    } else {
        records.maximum_value[record_index] = PackedIntegerValue{maximum};
    }
    records.bit_width[record_index] = bit_width;
    records.named_codes[record_index] = declarations.range(named_codes);
    records.operators[record_index] = declarations.range(operators);
    records.relationship[record_index] = relationship;
    auto analyze_projections_result{analyze_projections(
        diagnostics, sources, tokens, forms, evaluator, declarations, fields, record_id)};
    if (!analyze_projections_result) {
        return ioj::err<Result>(analyze_projections_result.error());
    }
    records.cpp_projection[record_index] = (*analyze_projections_result);
    return ioj::ok<Result>(record_id);
}

auto SchemaAnalyzer::analyze_normal_declaration(Diagnostics& diagnostics,
                                                Sources& sources,
                                                Tokens& tokens,
                                                Forms& forms,
                                                Evaluator& evaluator,
                                                Declarations& declarations,
                                                lispb::FormId const form)
    -> ErrorOr<DeclarationHandle> {
    using Result = ErrorOr<DeclarationHandle>;

    auto const kind{forms.head_keyword(tokens, form)};
    if (kind) {
        switch (*kind) {
            default:
                break;
            case LanguageKeyword::enum_:
                return analyze_enum(
                    diagnostics, sources, tokens, forms, evaluator, declarations, form);
            case LanguageKeyword::enum_array:
                return analyze_enum_array(
                    diagnostics, sources, tokens, forms, evaluator, declarations, form);
            case LanguageKeyword::integer_scalar:
                return analyze_integer_scalar(
                    diagnostics, sources, tokens, forms, evaluator, declarations, form);
            case LanguageKeyword::record:
            case LanguageKeyword::packed_record:
                return analyze_record(
                    diagnostics, sources, tokens, forms, evaluator, declarations, form, *kind);
            case LanguageKeyword::tagged_union:
                return analyze_tagged_union(
                    diagnostics, sources, tokens, forms, evaluator, declarations, form);
            case LanguageKeyword::table:
                return analyze_soa(
                    diagnostics, sources, tokens, forms, evaluator, declarations, form);
            case LanguageKeyword::facade:
                return analyze_facade(
                    diagnostics, sources, tokens, forms, evaluator, declarations, form);
        }
    }

    return ioj::err<Result>(diagnostics.add<DiagnosticKind::unknown_normal_module_declaration>(
        forms.token_span(tokens, form), forms.head(sources.strings(), tokens, form)));
}

auto SchemaAnalyzer::analyze_module(Diagnostics& diagnostics,
                                    Sources& sources,
                                    Tokens& tokens,
                                    Forms& forms,
                                    Evaluator& evaluator,
                                    Declarations& declarations,
                                    lispb::FormId const form) -> ErrorOr<ModuleHandle> {
    using Result = ErrorOr<ModuleHandle>;

    auto const head{forms.head_keyword(tokens, form)};
    if (head == LanguageKeyword::schema_module) {
        auto fields_result{Fields::make(diagnostics, sources, tokens, forms, form, *head, 1)};
        if (!fields_result) {
            return ioj::err<Result>(fields_result.error());
        }
        auto const fields{(*std::move(fields_result))};
        if (auto error{fields.validate(diagnostics,
                                       sources,
                                       tokens,
                                       forms,
                                       is_schema_schema_module_properties,
                                       is_schema_schema_module_declarations)};
            error.value) {
            return ioj::err<Result>(FailureId::make(error));
        }

        auto& modules{declarations.normal_modules};
        auto const module{modules.append()};
        auto const module_index{modules.index(module)};
        auto analyze_module_settings_result{
            analyze_module_settings(diagnostics, sources, tokens, forms, declarations, fields)};
        if (!analyze_module_settings_result) {
            return ioj::err<Result>(analyze_module_settings_result.error());
        }
        modules.settings[module_index] = (*analyze_module_settings_result);
        auto boolean_or_result{
            boolean_or(diagnostics, sources, tokens, forms, evaluator, fields, P::s7_constructors)};
        if (!boolean_or_result) {
            return ioj::err<Result>(boolean_or_result.error());
        }
        modules.s7_constructors[module_index] = (*boolean_or_result);
        std::vector<DeclarationHandle> module_declarations;
        DiagnosticId first_error{};
        for (auto const declaration_id : fields.declarations()) {
            auto analyze_item = [&]() -> DiagnosticId {
                auto const declaration{declaration_id};
                auto analyze_normal_declaration_result{analyze_normal_declaration(
                    diagnostics, sources, tokens, forms, evaluator, declarations, declaration)};
                if (!analyze_normal_declaration_result) {
                    return analyze_normal_declaration_result.error();
                }
                module_declarations.push_back((*analyze_normal_declaration_result));
                return {};
            };
            if (auto failure{analyze_item()}; failure.value && !first_error.value) {
                first_error = failure;
            }
        }

        if (first_error.value) {
            return ioj::err<Result>(FailureId::make(first_error));
        }

        modules.declarations[module_index] = declarations.range(module_declarations);
        return ioj::ok<Result>(module);
    }

    if (head == LanguageKeyword::settings_module) {
        auto fields_result2{Fields::make(diagnostics, sources, tokens, forms, form, *head, 1)};
        if (!fields_result2) {
            return ioj::err<Result>(fields_result2.error());
        }
        auto const fields{(*std::move(fields_result2))};
        if (auto error{fields.validate(diagnostics,
                                       sources,
                                       tokens,
                                       forms,
                                       is_schema_settings_module_properties,
                                       is_schema_settings_module_declarations)};
            error.value) {
            return ioj::err<Result>(FailureId::make(error));
        }

        auto storage_form_result{fields.required(diagnostics, sources, tokens, forms, P::storage)};
        if (!storage_form_result) {
            return ioj::err<Result>(storage_form_result.error());
        }
        auto const storage_form{(*storage_form_result)};
        auto storage_id_result{forms.identifier(
            diagnostics, sources, tokens, storage_form, "settings storage record")};
        if (!storage_id_result) {
            return ioj::err<Result>(storage_id_result.error());
        }
        auto const storage_id{(*storage_id_result)};
        auto const* storage_ref{tokens.reference_name(forms.token(storage_form))};
        auto const storage{storage_ref ? storage_ref->spelling : storage_id};
        auto optional_identifier_result{
            optional_identifier(diagnostics, sources, tokens, forms, fields, P::namespace_)};
        if (!optional_identifier_result) {
            return ioj::err<Result>(optional_identifier_result.error());
        }
        auto resolve_settings_storage_result{
            resolve_settings_storage(diagnostics,
                                     sources,
                                     tokens,
                                     forms,
                                     declarations,
                                     form,
                                     storage,
                                     (*optional_identifier_result))};
        if (!resolve_settings_storage_result) {
            return ioj::err<Result>(resolve_settings_storage_result.error());
        }
        auto const [state, owner]{(*resolve_settings_storage_result)};
        std::vector<SettingCategoryId> categories;
        std::vector<SettingId> settings;
        DiagnosticId first_error{};
        for (auto const declaration_id : fields.declarations()) {
            auto analyze_item = [&]() -> DiagnosticId {
                auto const declaration{declaration_id};
                if (forms.head_keyword(tokens, declaration) == LanguageKeyword::category) {
                    auto category_result{Fields::make(diagnostics,
                                                      sources,
                                                      tokens,
                                                      forms,
                                                      declaration,
                                                      LanguageKeyword::category,
                                                      2)};
                    if (!category_result) {
                        return category_result.error();
                    }
                    auto const category{(*std::move(category_result))};
                    if (auto error{category.validate(diagnostics, sources, tokens, forms)};
                        error.value) {
                        return error;
                    }

                    {
                        auto& records{declarations.setting_categories};
                        auto const record_id{records.append()};
                        auto const record_index{records.index(record_id)};
                        auto identifier_result{forms.identifier(diagnostics,
                                                                sources,
                                                                tokens,
                                                                category.positional(forms, 0),
                                                                "category name")};
                        if (!identifier_result) {
                            return identifier_result.error();
                        }
                        records.name[record_index] = (*identifier_result);
                        auto text_id_result{forms.text_id(diagnostics,
                                                          sources,
                                                          tokens,
                                                          category.positional(forms, 1),
                                                          "category label")};
                        if (!text_id_result) {
                            return text_id_result.error();
                        }
                        records.label[record_index] = (*text_id_result);
                        categories.push_back(record_id);
                    }
                } else {
                    auto analyze_setting_result{
                        analyze_setting(diagnostics,
                                        sources,
                                        tokens,
                                        forms,
                                        evaluator,
                                        declarations,
                                        declaration,
                                        state,
                                        declarations.module_settings_store.namespace_name[owner])};
                    if (!analyze_setting_result) {
                        return analyze_setting_result.error();
                    }
                    settings.push_back((*analyze_setting_result));
                }
                return {};
            };
            if (auto failure{analyze_item()}; failure.value && !first_error.value) {
                first_error = failure;
            }
        }

        if (first_error.value) {
            return ioj::err<Result>(FailureId::make(first_error));
        }

        auto& records{declarations.settings_modules};
        auto const record_id{records.append()};
        auto const record_index{records.index(record_id)};
        auto analyze_module_settings_result2{
            analyze_module_settings(diagnostics, sources, tokens, forms, declarations, fields)};
        if (!analyze_module_settings_result2) {
            return ioj::err<Result>(analyze_module_settings_result2.error());
        }
        records.settings[record_index] = (*analyze_module_settings_result2);
        records.storage_module[record_index] = owner;
        records.state_name[record_index] = storage;
        auto analyze_export_specifier_result{
            analyze_export_specifier(diagnostics, sources, tokens, forms, fields)};
        if (!analyze_export_specifier_result) {
            return ioj::err<Result>(analyze_export_specifier_result.error());
        }
        records.export_specifier[record_index] = (*analyze_export_specifier_result);
        records.categories[record_index] = declarations.range(categories);
        records.settings_list[record_index] = declarations.range(settings);
        return ioj::ok<Result>(record_id);
    }

    return ioj::err<Result>(diagnostics.add<DiagnosticKind::unknown_module_declaration>(
        forms.token_span(tokens, form), forms.head(sources.strings(), tokens, form)));
}

auto SchemaAnalyzer::analyze_external_integer(Diagnostics& diagnostics,
                                              Sources& sources,
                                              Tokens& tokens,
                                              Forms& forms,
                                              Evaluator& evaluator,
                                              RegisteredTypes& registered,
                                              lispb::FormId const form)
    -> ErrorOr<ExternalScalarId> {
    using Result = ErrorOr<ExternalScalarId>;

    auto& decls{registered.declarations};
    auto fields_result{
        Fields::make(diagnostics, sources, tokens, forms, form, LanguageKeyword::integer, 0)};
    if (!fields_result) {
        return ioj::err<Result>(fields_result.error());
    }
    auto const fields{(*std::move(fields_result))};
    if (auto error{fields.validate(diagnostics,
                                   sources,
                                   tokens,
                                   forms,
                                   is_schema_external_integer_properties,
                                   is_schema_external_integer_declarations)};
        error.value) {
        return ioj::err<Result>(FailureId::make(error));
    }

    auto required_result{fields.required(diagnostics, sources, tokens, forms, P::bit_width)};
    if (!required_result) {
        return ioj::err<Result>(required_result.error());
    }
    auto bounded_integer_result{evaluator.bounded_integer(
        diagnostics, sources, tokens, forms, (*required_result), "external integer bit width")};
    if (!bounded_integer_result) {
        return ioj::err<Result>(bounded_integer_result.error());
    }
    auto const width{(*bounded_integer_result)};
    if (width < 1 || width > 64) {
        return ioj::err<Result>(
            diagnostics.add<DiagnosticKind::external_integer_bit_width_must_be_in_the_range_1>(
                forms.token_span(tokens, form)));
    }

    auto required_result2{fields.required(diagnostics, sources, tokens, forms, P::signed_)};
    if (!required_result2) {
        return ioj::err<Result>(required_result2.error());
    }
    auto boolean_result{evaluator.boolean(
        diagnostics, sources, tokens, forms, (*required_result2), "external integer signedness")};
    if (!boolean_result) {
        return ioj::err<Result>(boolean_result.error());
    }
    auto const signedness{(*boolean_result)};
    auto const magnitude{std::uint64_t{1} << (width - 1)};
    auto const maximum{signedness    ? magnitude - 1
                       : width == 64 ? (std::numeric_limits<std::uint64_t>::max)()
                                     : (std::uint64_t{1} << width) - 1};
    auto minimum_value{signedness ? PackedIntegerValue::from_parts(true, magnitude)
                                  : PackedIntegerValue{0}};
    auto maximum_value{PackedIntegerValue{maximum}};
    if (auto const minimum{fields.optional(tokens, forms, P::minimum)}) {
        auto packed_integer_result{packed_integer(
            diagnostics, sources, tokens, forms, evaluator, *minimum, "external integer minimum")};
        if (!packed_integer_result) {
            return ioj::err<Result>(packed_integer_result.error());
        }
        minimum_value = (*packed_integer_result);
    }

    if (auto const maximum_form{fields.optional(tokens, forms, P::maximum)}) {
        auto packed_integer_result2{packed_integer(diagnostics,
                                                   sources,
                                                   tokens,
                                                   forms,
                                                   evaluator,
                                                   *maximum_form,
                                                   "external integer maximum")};
        if (!packed_integer_result2) {
            return ioj::err<Result>(packed_integer_result2.error());
        }
        maximum_value = (*packed_integer_result2);
    }

    std::vector<PackedNamedCodeId> named_codes;
    for (auto const declaration : fields.declarations()) {
        auto code_result{Fields::make(
            diagnostics, sources, tokens, forms, declaration, LanguageKeyword::code, 1)};
        if (!code_result) {
            return ioj::err<Result>(code_result.error());
        }
        auto const code{(*std::move(code_result))};
        if (auto error{code.validate(
                diagnostics, sources, tokens, forms, is_schema_integer_code_properties)};
            error.value) {
            return ioj::err<Result>(FailureId::make(error));
        }

        {
            auto& records{decls.packed_named_codes};
            auto const record_id{records.append()};
            auto const record_index{records.index(record_id)};
            auto identifier_result{forms.identifier(
                diagnostics, sources, tokens, code.positional(forms, 0), "code name")};
            if (!identifier_result) {
                return ioj::err<Result>(identifier_result.error());
            }
            records.name[record_index] = (*identifier_result);
            auto required_result3{code.required(diagnostics, sources, tokens, forms, P::value)};
            if (!required_result3) {
                return ioj::err<Result>(required_result3.error());
            }
            auto packed_integer_result3{packed_integer(
                diagnostics, sources, tokens, forms, evaluator, (*required_result3), "code value")};
            if (!packed_integer_result3) {
                return ioj::err<Result>(packed_integer_result3.error());
            }
            records.value[record_index] = (*packed_integer_result3);
            auto boolean_or_result{
                boolean_or(diagnostics, sources, tokens, forms, evaluator, code, P::sentinel)};
            if (!boolean_or_result) {
                return ioj::err<Result>(boolean_or_result.error());
            }
            records.sentinel[record_index] = (*boolean_or_result);
            named_codes.push_back(record_id);
        }
    }

    return ioj::ok<Result>(registered.add_integer(signedness,
                                                  minimum_value,
                                                  maximum_value,
                                                  static_cast<std::uint8_t>(width),
                                                  decls.range(named_codes)));
}

auto SchemaAnalyzer::analyze_type_definition(Diagnostics& diagnostics,
                                             Sources& sources,
                                             Tokens& tokens,
                                             Forms& forms,
                                             Evaluator& evaluator,
                                             lispb::FormId const form,
                                             TypeRegistry& registry) -> ErrorOr<TypeBinding> {
    using Result = ErrorOr<TypeBinding>;

    auto fields_result{
        Fields::make(diagnostics, sources, tokens, forms, form, LanguageKeyword::type, 1)};
    if (!fields_result) {
        return ioj::err<Result>(fields_result.error());
    }
    auto const fields{(*std::move(fields_result))};
    if (auto error{fields.validate(diagnostics,
                                   sources,
                                   tokens,
                                   forms,
                                   is_schema_type_definition_properties,
                                   is_schema_type_definition_declarations)};
        error.value) {
        return ioj::err<Result>(FailureId::make(error));
    }

    ExternalScalarId semantics;
    SchemaInitializer s7_default;
    auto& cpp_types{registry.cpp_types};
    auto required_result{fields.required(diagnostics, sources, tokens, forms, P::spelling)};
    if (!required_result) {
        return ioj::err<Result>(required_result.error());
    }
    auto text_result{forms.text(diagnostics, sources, tokens, (*required_result), "type spelling")};
    if (!text_result) {
        return ioj::err<Result>(text_result.error());
    }
    auto const spelling{std::string{(*text_result)}};
    std::vector<cpp::TypeDependencyId> dependencies;
    auto optional_text_result{
        optional_text(diagnostics, sources, tokens, forms, fields, P::header)};
    if (!optional_text_result) {
        return ioj::err<Result>(optional_text_result.error());
    }
    if (auto const header{(*optional_text_result)}) {
        dependencies.push_back(cpp_types.dependency(spelling, *header));
    }

    auto const type{cpp_types.intern(spelling, dependencies)};

    for (auto const declaration : fields.declarations()) {
        if (forms.head_keyword(tokens, declaration) == P::s7) {
            if (s7_default.kind != InitializerKind::absent) {
                return ioj::err<Result>(
                    diagnostics.add<DiagnosticKind::only_one_type_s7_form_is_permitted>(
                        forms.token_span(tokens, declaration)));
            }
            auto options_result{
                Fields::make(diagnostics, sources, tokens, forms, declaration, P::s7, 0)};
            if (!options_result) {
                return ioj::err<Result>(options_result.error());
            }
            auto const options{(*std::move(options_result))};
            if (auto error{options.validate(
                    diagnostics, sources, tokens, forms, is_schema_type_s7_properties)};
                error.value) {
                return ioj::err<Result>(FailureId::make(error));
            }

            auto value_result{analyze_initializer(diagnostics,
                                                  sources,
                                                  tokens,
                                                  forms,
                                                  evaluator,
                                                  registry.declarations,
                                                  options,
                                                  P::s7)};
            if (!value_result) {
                return ioj::err<Result>(value_result.error());
            }
            auto const value{(*value_result)};
            if (!value) {
                return ioj::err<Result>(diagnostics.add<DiagnosticKind::type_s7_requires_default>(
                    forms.token_span(tokens, declaration)));
            }
            s7_default = *value;
            continue;
        }
        if (semantics.kind() != ExternalScalarKind::none) {
            return ioj::err<Result>(
                diagnostics.add<DiagnosticKind::type_may_have_only_one_scalar_description>(
                    forms.token_span(tokens, declaration)));
        }

        if (forms.head_keyword(tokens, declaration) == LanguageKeyword::integer) {
            auto analyze_external_integer_result{analyze_external_integer(
                diagnostics, sources, tokens, forms, evaluator, registry.registered, declaration)};
            if (!analyze_external_integer_result) {
                return ioj::err<Result>(analyze_external_integer_result.error());
            }
            semantics = (*analyze_external_integer_result);
        } else {
            auto float_fields_result{Fields::make(diagnostics,
                                                  sources,
                                                  tokens,
                                                  forms,
                                                  declaration,
                                                  LanguageKeyword::floating_point,
                                                  0)};
            if (!float_fields_result) {
                return ioj::err<Result>(float_fields_result.error());
            }
            auto const float_fields{(*std::move(float_fields_result))};
            if (auto error{float_fields.validate(
                    diagnostics, sources, tokens, forms, is_schema_external_float_properties)};
                error.value) {
                return ioj::err<Result>(FailureId::make(error));
            }

            auto required_result2{
                float_fields.required(diagnostics, sources, tokens, forms, P::format)};
            if (!required_result2) {
                return ioj::err<Result>(required_result2.error());
            }
            auto keyword_result{forms.keyword(diagnostics,
                                              sources,
                                              tokens,
                                              (*required_result2),
                                              "floating-point format",
                                              is_schema_float_format)};
            if (!keyword_result) {
                return ioj::err<Result>(keyword_result.error());
            }
            semantics = registry.registered.add_float_format((*keyword_result));
        }
    }

    auto const id{registry.registered.append(type, semantics)};
    registry.registered.s7_defaults[registry.registered.index(id)] = s7_default;
    auto identifier_result{
        forms.identifier(diagnostics, sources, tokens, fields.positional(forms, 0), "type name")};
    if (!identifier_result) {
        return ioj::err<Result>(identifier_result.error());
    }
    return ioj::ok<Result>(TypeBinding{(*identifier_result), id});
}

}
