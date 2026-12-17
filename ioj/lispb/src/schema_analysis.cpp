#include "schema_analysis.h"

#include <lispb/cpp/cpp_types.h>
#include <lispb/cpp/identifiers.h>
#include <lispb/cpp/indices.h>
#include <lispb/diagnostics.h>
#include <lispb/error_or.h>
#include <lispb/identifier_spelling.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/schema.h>
#include <lispb/schema/bit_width.h>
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
#include <lispb/syntax/reference_name.h>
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
using P = LanguageKeyword;

static auto canonical_name(Strings& strings, StringId id) -> StringId {
    auto const text{strings.view(id)};
    if (!text.contains('-') || text == "operator-" || text == "operator-=") {
        return id;
    }
    std::string name{text};
    std::ranges::replace(name, '-', '_');
    return strings.intern(name);
}
auto SchemaAnalyzer::text_id(FormId form, std::string_view purpose) -> ErrorOr<StringId> {
    return forms.text_id(diagnostics, sources, tokens, form, purpose);
}
auto SchemaAnalyzer::symbol(FormId form, std::string_view purpose) -> ErrorOr<StringId> {
    using Result = ErrorOr<StringId>;
    auto raw{forms.identifier(diagnostics, sources, tokens, form, purpose)};
    RETURN_IF_ERROR(raw);
    auto const id{canonical_name(sources.strings(), *raw)};
    if (id != *raw && sources.strings().view(id).starts_with("lispb_gensym_")) {
        return err<Result>(diagnostics.add<DiagnosticKind::reserved_gensym_prefix>(
            forms.token_span(tokens, form)));
    }
    return ok<Result>(id);
}
auto SchemaAnalyzer::identifier(FormId form, std::string_view purpose) -> ErrorOr<StringId> {
    using Result = ErrorOr<StringId>;
    auto id{symbol(form, purpose)};
    RETURN_IF_ERROR(id);
    auto const value{sources.strings().view(*id)};
    auto const span{forms.token_span(tokens, form)};
    if (!is_identifier_spelling(value)) {
        return err<Result>(
            diagnostics.add<DiagnosticKind::must_be_a_cpp_identifier>(span, purpose, value));
    }
    if (cpp::is_reserved_identifier(value)) {
        return err<Result>(diagnostics.add<DiagnosticKind::must_not_be_a_reserved_cpp_identifier>(
            span, purpose, value));
    }
    return id;
}
auto SchemaAnalyzer::keyword(FormId form, std::string_view purpose, Fields::Predicate allowed)
    -> ErrorOr<P> {
    return forms.keyword(diagnostics, sources, tokens, form, purpose, allowed);
}
auto SchemaAnalyzer::keywords(Fields const& fields, P key, Fields::Predicate allowed)
    -> ErrorOr<SchemaRange<P>> {
    using Result = ErrorOr<SchemaRange<P>>;
    std::vector<P> values;
    if (auto list{fields.optional(key)}) {
        auto const purpose{to_serialized_string(key)};
        if (!forms.is_list(tokens, *list)) {
            return err<Result>(diagnostics.add<DiagnosticKind::must_be_a_list>(
                forms.token_span(tokens, *list), purpose));
        }
        for (auto item : forms.children(*list)) {
            auto value{keyword(item, purpose, allowed)};
            RETURN_IF_ERROR(value);
            if (std::ranges::contains(values, *value)) {
                auto span{forms.token_span(tokens, item)};
                return err<Result>(
                    key == P::operators
                        ? diagnostics.add<DiagnosticKind::duplicate_integer_scalar_operator>(span)
                        : diagnostics.add<DiagnosticKind::has_an_invalid_or_duplicate_helper>(
                              span, purpose));
            }
            values.push_back(*value);
        }
    }
    return ok<Result>(declarations.range(values));
}
auto SchemaAnalyzer::width(FormId form, std::string_view purpose) -> ErrorOr<BitWidth> {
    using Result = ErrorOr<BitWidth>;
    auto value{evaluator.bounded_integer(diagnostics, sources, tokens, forms, form, purpose)};
    RETURN_IF_ERROR(value);
    if (*value < 1 || *value > 64) {
        return err<Result>(diagnostics.add<DiagnosticKind::must_be_in_the_range_got>(
            forms.span(tokens, form), purpose, 1, 64, *value));
    }
    return ok<Result>(BitWidth::make(static_cast<std::uint8_t>(*value)));
}
auto SchemaAnalyzer::optional_type(Fields const& fields, P key)
    -> ErrorOr<std::optional<TypeRefId>> {
    using Result = ErrorOr<std::optional<TypeRefId>>;
    if (auto value{fields.optional(key)}) {
        auto type{analyze_type_ref(*value)};
        RETURN_IF_ERROR(type);
        return ok<Result>(*type);
    }
    return ok<Result>(std::nullopt);
}

auto SchemaAnalyzer::read_fields(FormId form,
                                 LanguageKeyword head,
                                 std::size_t positionals,
                                 Fields::Predicate properties,
                                 Fields::Predicate children,
                                 bool allow_references) -> ErrorOr<Fields> {
    return Fields::make(diagnostics,
                        sources,
                        tokens,
                        forms,
                        form,
                        head,
                        positionals,
                        properties,
                        children,
                        allow_references);
}

auto SchemaAnalyzer::optional_string(Fields const& fields, LanguageKeyword key, StringReader read)
    -> ErrorOr<std::optional<StringId>> {
    using Result = ErrorOr<std::optional<StringId>>;
    auto const value{fields.optional(key)};
    if (!value) {
        return ok<Result>(std::nullopt);
    }
    auto id{(this->*read)(*value, to_serialized_string(key))};
    RETURN_IF_ERROR(id);
    return ok<Result>(*id);
}

auto SchemaAnalyzer::analyze_export_specifier(Fields const& fields) -> ErrorOr<StringId> {
    using Result = ErrorOr<StringId>;

    auto const value{fields.optional(P::export_specifier)};
    if (!value) {
        return ok<Result>(StringId{});
    }

    auto identifier{this->identifier(*value, "export specifier")};
    RETURN_IF_ERROR(identifier);
    auto const result{*identifier};
    if (result.value == 0) {
        return err<Result>(diagnostics.add<DiagnosticKind::export_specifier_cannot_be_empty>(
            forms.token_span(tokens, *value)));
    }

    return ok<Result>(result);
}

auto SchemaAnalyzer::string_list(FormId form, std::string_view purpose, StringReader read)
    -> ErrorOr<std::vector<StringId>> {
    using Result = ErrorOr<std::vector<StringId>>;

    if (!forms.is_list(tokens, form)) {
        return err<Result>(diagnostics.add<DiagnosticKind::must_be_a_list>(
            forms.token_span(tokens, form), purpose));
    }

    std::vector<StringId> result;
    result.reserve(forms.children(form).size());
    for (auto const child : forms.children(form)) {
        ASSIGN_OR_RETURN(result.emplace_back(), (this->*read)(child, purpose));
    }

    return ok<Result>(std::move(result));
}

auto SchemaAnalyzer::optional_list(Fields const& fields, LanguageKeyword key, StringReader read)
    -> ErrorOr<std::vector<StringId>> {
    using Result = ErrorOr<std::vector<StringId>>;
    if (auto const value{fields.optional(key)}) {
        return string_list(*value, to_serialized_string(key), read);
    }
    return ok<Result>();
}

auto SchemaAnalyzer::unsigned_integer(FormId const form, std::string_view const purpose)
    -> ErrorOr<std::uint64_t> {
    using Result = ErrorOr<std::uint64_t>;

    auto value_result{evaluator.integer(diagnostics, sources, tokens, forms, form, purpose)};
    RETURN_IF_ERROR(value_result);
    auto const value{*value_result};
    if (value.negative) {
        return err<Result>(diagnostics.add<DiagnosticKind::requires_a_nonnegative_integer_got>(
            forms.span(tokens, form), purpose, value.magnitude));
    }
    return ok<Result>(value.magnitude);
}

auto SchemaAnalyzer::cpp_lines_or(Fields const& fields, LanguageKeyword const key)
    -> ErrorOr<std::vector<StringId>> {
    using Result = ErrorOr<std::vector<StringId>>;

    auto const value{fields.optional(key)};
    if (!value.has_value()) {
        return ok<Result>(std::vector<StringId>{});
    }

    if (tokens.kind(forms.token(*value)) != TokenKind::raw_literal) {
        return string_list(*value, to_serialized_string(key), &SchemaAnalyzer::text_id);
    }

    if (tokens.keyword(forms.token(*value)) != LanguageKeyword::cpp) {
        return err<Result>(diagnostics.add<DiagnosticKind::requires_a_cpp_raw_literal_got>(
            forms.token_span(tokens, *value),
            key,
            tokens.tag(sources.strings(), forms.token(*value))));
    }

    if (tokens.text(sources.strings(), forms.token(*value)).empty()) {
        return ok<Result>(std::vector<StringId>{});
    }

    return ok<Result>(std::vector<StringId>{tokens.text_id(forms.token(*value))});
}

auto SchemaAnalyzer::boolean_or(Fields const& fields,
                                LanguageKeyword const key,
                                bool const fallback) -> ErrorOr<bool> {
    using Result = ErrorOr<bool>;

    auto const value{fields.optional(key)};
    if (value) {
        return evaluator.boolean(
            diagnostics, sources, tokens, forms, *value, to_serialized_string(key));
    }
    return ok<Result>(fallback);
}

auto SchemaAnalyzer::analyze_type_ref(FormId const form) -> ErrorOr<TypeRefId> {
    using Result = ErrorOr<TypeRefId>;

    auto& records{declarations.type_refs};
    auto const record_id{records.append()};
    auto name_form{form};
    if (forms.is_list(tokens, form)) {
        auto fields_result{
            read_fields(form, LanguageKeyword::type_ref, 1, is_schema_type_ref_properties)};
        RETURN_IF_ERROR(fields_result);
        auto const fields{std::move(*fields_result)};

        name_form = fields.positional(0);
        auto optional_text_id_result{optional_string(fields, P::suffix)};
        RETURN_IF_ERROR(optional_text_id_result);
        records.suffix[record_id] = optional_text_id_result->value_or(StringId{});
        ASSIGN_OR_RETURN(records.nested[record_id], optional_string(fields, P::nested));
    }
    ASSIGN_OR_RETURN(records.name[record_id],
                     forms.identifier(diagnostics, sources, tokens, name_form, "type reference"));
    if (!records.name[record_id].value ||
        (records.nested[record_id] && !records.nested[record_id]->value)) {
        return err<Result>(diagnostics.add<DiagnosticKind::must_not_be_empty>(
            forms.token_span(tokens, form), "type reference"));
    }
    if (auto const* reference{tokens.reference_name(forms.token(name_form))}) {
        auto logical{*reference};
        logical.name = canonical_name(sources.strings(), logical.name);
        if (reference->spelling == reference->name) {
            logical.spelling = logical.name;
        }
        records.logical_names.emplace(record_id, logical);
    } else if (forms.is_bare(tokens, name_form) &&
               sources.strings().view(records.name[record_id]).find_first_of(" :<>()[]*&") ==
                   std::string_view::npos) {
        records.name[record_id] = canonical_name(sources.strings(), records.name[record_id]);
    }
    return ok<Result>(record_id);
}

auto SchemaAnalyzer::analyze_initializer(Fields const& fields, LanguageKeyword context)
    -> ErrorOr<std::optional<SchemaInitializer>> {
    using Result = ErrorOr<std::optional<SchemaInitializer>>;

    auto const form{fields.optional(P::default_)};
    if (!form) {
        return ok<Result>(std::optional<SchemaInitializer>{});
    }
    auto& values{declarations.initializers};
    auto const add = [&](InitializerKind kind, auto& column, auto value) {
        auto const index{static_cast<std::uint32_t>(column.size())};
        column.push_back(value);
        return SchemaInitializer{kind, index, forms.span(tokens, *form)};
    };
    if (tokens.kind(forms.token(*form)) == TokenKind::raw_literal) {
        auto const tag{context == P::s7 ? LanguageKeyword::s7 : LanguageKeyword::cpp};
        if (tokens.keyword(forms.token(*form)) != tag) {
            return err<Result>(diagnostics.add<DiagnosticKind::expected_a_initializer>(
                forms.token_span(tokens, *form), tag));
        }
        if (context == P::s7 &&
            tokens.text(sources.strings(), forms.token(*form)).find_first_not_of(" \t\r\n") ==
                std::string_view::npos) {
            return err<Result>(
                diagnostics.add<DiagnosticKind::expected_a_scheme_default_expression>(
                    forms.token_span(tokens, *form)));
        }
        return ok<Result>(
            add(InitializerKind::target, values.texts, tokens.text_id(forms.token(*form))));
    }
    auto id_result{evaluator.evaluate(diagnostics, sources, tokens, forms, *form)};
    RETURN_IF_ERROR(id_result);
    auto const id{*id_result};
    switch (id.kind()) {
        case ValueKind::integer:
            return ok<Result>(
                add(InitializerKind::integer, values.integers, evaluator.integer(id)));
        case ValueKind::float32:
            return ok<Result>(
                add(InitializerKind::float32, values.float32_values, evaluator.float32(id)));
        case ValueKind::float64:
            return ok<Result>(
                add(InitializerKind::float64, values.float64_values, evaluator.float64(id)));
        case ValueKind::string:
            return ok<Result>(add(InitializerKind::string, values.texts, evaluator.string(id)));
        case ValueKind::boolean:
            return ok<Result>(SchemaInitializer{InitializerKind::boolean,
                                                static_cast<std::uint32_t>(evaluator.boolean(id)),
                                                forms.span(tokens, *form)});
        case ValueKind::syntax:
            if (context == P::member && forms.is_bare(tokens, evaluator.quoted(id)) &&
                tokens.keyword(forms.token(evaluator.quoted(id))) == P::default_) {
                return ok<Result>(
                    SchemaInitializer{InitializerKind::type_default, 0, forms.span(tokens, *form)});
            }
            if (context == P::s7) {
                return err<Result>(
                    diagnostics.add<DiagnosticKind::expected_a_scalar_initializer_or_s7_expression>(
                        forms.token_span(tokens, *form)));
            }
            return err<Result>(
                diagnostics.add<DiagnosticKind::expected_a_scalar_initializer_or_cpp_expression>(
                    forms.token_span(tokens, *form)));
    }
    std::unreachable();
}
auto SchemaAnalyzer::analyze_parameter(FormId const form) -> ErrorOr<ParameterId> {
    using Result = ErrorOr<ParameterId>;

    auto fields{read_fields(form, LanguageKeyword::parameter, 2, is_schema_parameter_properties)};
    RETURN_IF_ERROR(fields);

    auto& records{declarations.parameters};
    auto const record_id{records.append()};
    ASSIGN_OR_RETURN(records.type[record_id], analyze_type_ref(fields->positional(1)));
    ASSIGN_OR_RETURN(records.name[record_id], identifier(fields->positional(0), "parameter name"));
    ASSIGN_OR_RETURN(records.default_value[record_id], analyze_initializer(*fields, P::parameter));
    ASSIGN_OR_RETURN(records.is_pack[record_id], boolean_or(*fields, P::pack));
    return ok<Result>(record_id);
}

auto SchemaAnalyzer::analyze_function(FormId const form, bool soa_owner)
    -> ErrorOr<FunctionSchemaId> {
    using Result = ErrorOr<FunctionSchemaId>;

    auto fields{read_fields(form,
                            *forms.head_keyword(tokens, form),
                            2,
                            is_schema_function_properties,
                            is_schema_callable_declarations)};
    RETURN_IF_ERROR(fields);

    std::vector<ParameterId> parameters;
    for (auto const declaration : fields->declarations()) {
        ASSIGN_OR_RETURN(parameters.emplace_back(), analyze_parameter(declaration));
    }

    auto is_static_result{boolean_or(*fields, P::static_)};
    RETURN_IF_ERROR(is_static_result);
    auto const is_static{*is_static_result};
    auto boolean_or_result{boolean_or(
        *fields,
        P::const_,
        forms.head_keyword(tokens, form) == LanguageKeyword::view_function && !is_static)};
    RETURN_IF_ERROR(boolean_or_result);
    auto const is_const{*boolean_or_result};
    if (forms.head_keyword(tokens, form) == LanguageKeyword::view_function && !is_static &&
        !is_const) {
        return err<Result>(
            diagnostics.add<DiagnosticKind::mutable_view_function>(forms.token_span(tokens, form)));
    }

    auto body_lines_result{cpp_lines_or(*fields, P::body)};
    RETURN_IF_ERROR(body_lines_result);
    auto body_lines{std::move(*body_lines_result)};
    if (fields->optional(P::body).has_value() && body_lines.empty()) {
        body_lines.emplace_back();
    }

    if (fields->optional(P::append_columns) && !soa_owner) {
        return err<Result>(
            diagnostics.add<DiagnosticKind::append_columns_requires_an_owning_soa_function>(
                forms.token_span(tokens, form)));
    }

    auto& records{declarations.functions};
    auto const record_id{records.append()};
    ASSIGN_OR_RETURN(records.name[record_id], symbol(fields->positional(0), "function name"));
    ASSIGN_OR_RETURN(records.return_type[record_id], analyze_type_ref(fields->positional(1)));
    records.parameters[record_id] = declarations.range(parameters);
    records.body_lines[record_id] = declarations.range(body_lines);
    if (fields->optional(P::append_columns)) {
        auto identifier_list_or_result{
            optional_list(*fields, P::append_columns, &SchemaAnalyzer::symbol)};
        RETURN_IF_ERROR(identifier_list_or_result);
        records.append_columns[record_id] =
            declarations.range(std::move(*identifier_list_or_result));
    }

    auto identifier_list_or_result2{
        optional_list(*fields, P::dependencies, &SchemaAnalyzer::symbol)};
    RETURN_IF_ERROR(identifier_list_or_result2);
    records.dependencies[record_id] = declarations.range(std::move(*identifier_list_or_result2));
    ASSIGN_OR_RETURN(records.trailing_return_type[record_id],
                     optional_type(*fields, P::trailing_return_type));
    records.is_const[record_id] = is_const;
    ASSIGN_OR_RETURN(records.is_noexcept[record_id], boolean_or(*fields, P::noexcept_));
    records.is_static[record_id] = is_static;
    ASSIGN_OR_RETURN(records.is_inline[record_id], boolean_or(*fields, P::inline_));
    ASSIGN_OR_RETURN(records.definition_in_source[record_id],
                     boolean_or(*fields, P::definition_in_source));
    ASSIGN_OR_RETURN(records.template_parameters[record_id],
                     optional_string(*fields, P::template_parameters));
    ASSIGN_OR_RETURN(records.requires_clause[record_id], optional_string(*fields, P::requires_));
    ASSIGN_OR_RETURN(records.is_constexpr[record_id], boolean_or(*fields, P::constexpr_));
    ASSIGN_OR_RETURN(records.is_nodiscard[record_id], boolean_or(*fields, P::nodiscard));
    return ok<Result>(record_id);
}

auto SchemaAnalyzer::analyze_column(FormId const form) -> ErrorOr<SoaMemberId> {
    using Result = ErrorOr<SoaMemberId>;

    auto fields{read_fields(form,
                            LanguageKeyword::column,
                            2,
                            is_schema_soa_member_properties,
                            is_schema_member_declarations)};
    RETURN_IF_ERROR(fields);

    std::vector<SoaMaskDimensionId> mask_dimensions;
    if (auto const dimensions{fields->optional(P::mask_dimensions)}) {
        if (!forms.is_list(tokens, *dimensions)) {
            return err<Result>(diagnostics.add<DiagnosticKind::mask_dimensions_must_be_a_list>(
                forms.token_span(tokens, *dimensions)));
        }

        for (auto const& dimension : forms.children(*dimensions)) {
            if (!forms.is_list(tokens, dimension) || forms.children(dimension).size() != 2) {
                return err<Result>(
                    diagnostics
                        .add<DiagnosticKind::
                                 mask_dimension_must_contain_an_index_name_and_extent_expression>(
                            forms.token_span(tokens, dimension)));
            }
            {
                auto& records{declarations.soa_mask_dimensions};
                auto const record_id{records.append()};
                ASSIGN_OR_RETURN(
                    records.index_name[record_id],
                    identifier(forms.children(dimension)[0], "mask dimension index name"));
                ASSIGN_OR_RETURN(records.extent[record_id],
                                 forms.text_id(diagnostics,
                                               sources,
                                               tokens,
                                               forms.children(dimension)[1],
                                               "mask dimension extent"));
                mask_dimensions.push_back(record_id);
            }
        }
    }

    std::optional<SemanticRelationId> relationship;
    for (auto const declaration : fields->declarations()) {
        if (relationship.has_value()) {
            return err<Result>(
                diagnostics.add<DiagnosticKind::table_column_may_have_only_one_relationship>(
                    forms.token_span(tokens, declaration)));
        }
        ASSIGN_OR_RETURN(relationship, analyze_relation(declaration));
    }

    auto& records{declarations.soa_members};
    auto const record_id{records.append()};
    ASSIGN_OR_RETURN(records.name[record_id], identifier(fields->positional(0), "column name"));
    ASSIGN_OR_RETURN(records.type[record_id], analyze_type_ref(fields->positional(1)));
    ASSIGN_OR_RETURN(records.equivalent_member[record_id],
                     optional_string(*fields, P::equivalent_member, &SchemaAnalyzer::symbol));
    ASSIGN_OR_RETURN(records.equivalent_accessor[record_id],
                     boolean_or(*fields, P::equivalent_accessor));
    ASSIGN_OR_RETURN(records.mask_field[record_id], boolean_or(*fields, P::mask_field));
    records.mask_dimensions[record_id] = declarations.range(mask_dimensions);
    records.relationship[record_id] = relationship;
    return ok<Result>(record_id);
}

auto SchemaAnalyzer::analyze_soa(FormId const form) -> ErrorOr<DeclarationHandle> {
    using Result = ErrorOr<DeclarationHandle>;

    auto fields{read_fields(
        form, LanguageKeyword::table, 1, is_schema_soa_properties, is_schema_soa_declarations)};
    RETURN_IF_ERROR(fields);

    std::vector<SoaMemberId> members;
    std::vector<FunctionSchemaId> functions;
    std::vector<FunctionSchemaId> const_view_functions;
    std::vector<FunctionSchemaId> mutable_view_functions;
    for (auto const declaration : fields->declarations()) {
        auto const head{forms.head_keyword(tokens, declaration)};
        if (head == LanguageKeyword::column) {
            ASSIGN_OR_RETURN(members.emplace_back(), analyze_column(declaration));
        } else if (head == LanguageKeyword::function) {
            ASSIGN_OR_RETURN(functions.emplace_back(), analyze_function(declaration, true));
        } else if (head == LanguageKeyword::view_function) {
            ASSIGN_OR_RETURN(const_view_functions.emplace_back(), analyze_function(declaration));
        } else if (head == LanguageKeyword::mutable_view_function) {
            ASSIGN_OR_RETURN(mutable_view_functions.emplace_back(), analyze_function(declaration));
        }
    }

    auto& records{declarations.soas};
    auto const record_id{records.append()};
    ASSIGN_OR_RETURN(records.name[record_id], identifier(fields->positional(0), "struct name"));
    records.members[record_id] = declarations.range(members);
    ASSIGN_OR_RETURN(records.export_specifier[record_id], analyze_export_specifier(*fields));
    records.functions[record_id] = declarations.range(functions);
    records.mutable_view_functions[record_id] = declarations.range(mutable_view_functions);
    auto text_id_list_or_result{optional_list(*fields, P::using_declarations)};
    RETURN_IF_ERROR(text_id_list_or_result);
    records.using_declarations[record_id] = declarations.range(std::move(*text_id_list_or_result));
    ASSIGN_OR_RETURN(records.equivalent_type[record_id],
                     optional_type(*fields, P::equivalent_type));
    ASSIGN_OR_RETURN(records.equivalent_constructor[record_id],
                     optional_string(*fields, P::equivalent_constructor));
    ASSIGN_OR_RETURN(records.field_mask_name[record_id],
                     optional_string(*fields, P::field_mask_name, &SchemaAnalyzer::identifier));
    ASSIGN_OR_RETURN(records.field_enum_name[record_id],
                     optional_string(*fields, P::field_enum_name, &SchemaAnalyzer::identifier));
    records.const_view_functions[record_id] = declarations.range(const_view_functions);
    return ok<Result>(record_id);
}

auto SchemaAnalyzer::analyze_module_settings(Fields const& fields) -> ErrorOr<ModuleSettingsId> {
    using Result = ErrorOr<ModuleSettingsId>;

    auto source_result{optional_string(fields, P::source)};
    RETURN_IF_ERROR(source_result);
    auto const source{*source_result};
    auto& records{declarations.module_settings_store};
    auto const record_id{records.append()};
    ASSIGN_OR_RETURN(
        records.name[record_id],
        forms.identifier(diagnostics, sources, tokens, fields.positional(0), "module name"));
    auto optional_text_id_result{optional_string(fields, P::header)};
    RETURN_IF_ERROR(optional_text_id_result);
    records.header[record_id] = optional_text_id_result->value_or(StringId{});
    records.source[record_id] = source;
    ASSIGN_OR_RETURN(records.namespace_name[record_id],
                     optional_string(fields, P::namespace_, &SchemaAnalyzer::symbol));
    auto cpp_lines_or_result{cpp_lines_or(fields, P::prelude)};
    RETURN_IF_ERROR(cpp_lines_or_result);
    records.prelude_lines[record_id] = declarations.range(std::move(*cpp_lines_or_result));
    auto cpp_lines_or_result2{cpp_lines_or(fields, P::epilogue)};
    RETURN_IF_ERROR(cpp_lines_or_result2);
    records.epilogue_lines[record_id] = declarations.range(std::move(*cpp_lines_or_result2));
    return ok<Result>(record_id);
}

auto SchemaAnalyzer::analyze_relation(FormId const form) -> ErrorOr<SemanticRelationId> {
    using Result = ErrorOr<SemanticRelationId>;

    auto relation_result{
        read_fields(form, LanguageKeyword::relation, 2, is_schema_relation_properties)};
    RETURN_IF_ERROR(relation_result);
    auto const relation{std::move(*relation_result)};

    auto const unit{relation.optional(P::unit)};
    auto& records{declarations.semantic_relations};
    auto const record_id{records.append()};
    ASSIGN_OR_RETURN(
        records.kind[record_id],
        keyword(relation.positional(0), "semantic relationship kind", is_schema_relation));
    ASSIGN_OR_RETURN(records.target[record_id], analyze_type_ref(relation.positional(1)));
    if (unit) {
        ASSIGN_OR_RETURN(records.unit[record_id],
                         keyword(*unit, "semantic relation unit", is_schema_relation_unit));
    }
    if ((records.kind[record_id] == P::offset_into) != unit.has_value()) {
        auto span{forms.token_span(tokens, form)};
        return err<Result>(
            unit ? diagnostics.add<DiagnosticKind::unit_is_only_valid_for_offset_into>(
                       span, "relationship")
                 : diagnostics.add<DiagnosticKind::offset_into_requires_an_explicit_unit>(
                       span, "relationship"));
    }
    return ok<Result>(record_id);
}

auto SchemaAnalyzer::analyze_projections(Fields const& owner, DeclarationHandle declaration)
    -> ErrorOr<bool> {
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
            return err<Result>(
                diagnostics.add<DiagnosticKind::only_one_projections_form_is_permitted>(
                    forms.token_span(tokens, form)));
        }
        seen = true;
        auto projections_result{read_fields(
            form, LanguageKeyword::projections, 0, nullptr, is_schema_projections_declarations)};
        RETURN_IF_ERROR(projections_result);
        auto const projections{std::move(*projections_result)};

        for (auto const projection : projections.declarations()) {
            if (forms.head_keyword(tokens, projection) == LanguageKeyword::s7) {
                if (kind != LanguageKeyword::record && kind != LanguageKeyword::enum_array) {
                    return err<Result>(
                        diagnostics.add<
                            DiagnosticKind::s7_projection_is_not_supported_on_this_declaration>(
                            forms.token_span(tokens, projection)));
                }
                auto& slot{kind == LanguageKeyword::record
                               ? declarations.records.s7_projection[declaration]
                               : declarations.enum_arrays.s7_projection[declaration]};
                if (slot) {
                    return err<Result>(
                        diagnostics.add<DiagnosticKind::only_one_s7_projection_is_permitted>(
                            forms.token_span(tokens, projection)));
                }

                auto fields_result{read_fields(projection,
                                               LanguageKeyword::s7,
                                               0,
                                               kind == LanguageKeyword::enum_array
                                                   ? is_schema_s7_array_properties
                                                   : is_schema_s7_projection_properties)};
                RETURN_IF_ERROR(fields_result);
                auto const fields{std::move(*fields_result)};

                auto& s7{slot.emplace()};
                auto required_result{fields.required(diagnostics, P::tag)};
                RETURN_IF_ERROR(required_result);
                ASSIGN_OR_RETURN(
                    s7.tag,
                    forms.text_id(diagnostics, sources, tokens, *required_result, "S7 record tag"));
                if (kind == LanguageKeyword::enum_array) {
                    continue;
                }

                ASSIGN_OR_RETURN(s7.positional, boolean_or(fields, P::positional));
                ASSIGN_OR_RETURN(s7.constructor, boolean_or(fields, P::constructor, true));
                auto text_id_list_or_result{optional_list(fields, P::reader_includes)};
                RETURN_IF_ERROR(text_id_list_or_result);
                s7.reader_includes = declarations.range(std::move(*text_id_list_or_result));
                continue;
            }

            if (result) {
                return err<Result>(
                    diagnostics.add<DiagnosticKind::only_one_cpp_projection_is_permitted>(
                        forms.token_span(tokens, projection)));
            }

            auto cpp_result{read_fields(projection, LanguageKeyword::cpp, 0, nullptr)};
            RETURN_IF_ERROR(cpp_result);
            auto const cpp{std::move(*cpp_result)};

            result = true;
        }
    }

    return ok<Result>(result);
}

auto SchemaAnalyzer::analyze_enumerator(Fields const& value) -> ErrorOr<EnumeratorId> {
    using Result = ErrorOr<EnumeratorId>;

    auto& records{declarations.enumerators};
    auto const id{records.append()};
    ASSIGN_OR_RETURN(records.name[id], identifier(value.positional(0), "enumerator name"));
    if (auto const operand{value.optional(P::value)}) {
        ASSIGN_OR_RETURN(
            records.initializer[id],
            evaluator.integer(diagnostics, sources, tokens, forms, *operand, "enum value"));
    }
    ASSIGN_OR_RETURN(records.display_name[id], optional_string(value, P::display_name));
    ASSIGN_OR_RETURN(records.serialized_name[id], optional_string(value, P::serialized_name));
    ASSIGN_OR_RETURN(records.sentinel[id], boolean_or(value, P::sentinel));
    auto identifier_list_or_result{optional_list(value, P::groups, &SchemaAnalyzer::symbol)};
    RETURN_IF_ERROR(identifier_list_or_result);
    records.groups[id] = declarations.range(std::move(*identifier_list_or_result));
    return ok<Result>(id);
}

auto SchemaAnalyzer::analyze_enum_array(FormId const form) -> ErrorOr<DeclarationHandle> {
    using Result = ErrorOr<DeclarationHandle>;

    auto fields{read_fields(form,
                            LanguageKeyword::enum_array,
                            1,
                            is_schema_enum_array_properties,
                            is_schema_enum_array_declarations)};
    RETURN_IF_ERROR(fields);

    auto& arrays{declarations.enum_arrays};
    auto const id{arrays.append()};
    ASSIGN_OR_RETURN(arrays.name[id], identifier(fields->positional(0), "enum-array name"));
    ASSIGN_OR_RETURN(arrays.cpp_projection[id], analyze_projections(*fields, id));
    auto required_result{fields->required(diagnostics, P::index)};
    RETURN_IF_ERROR(required_result);
    ASSIGN_OR_RETURN(arrays.index_type[id], analyze_type_ref(*required_result));
    auto required_result2{fields->required(diagnostics, P::value)};
    RETURN_IF_ERROR(required_result2);
    ASSIGN_OR_RETURN(arrays.value_type[id], analyze_type_ref(*required_result2));
    return ok<Result>(id);
}

auto SchemaAnalyzer::analyze_enum(FormId const form, std::vector<EnumeratorId> values)
    -> ErrorOr<DeclarationHandle> {
    using Result = ErrorOr<DeclarationHandle>;

    auto fields{read_fields(form,
                            *forms.head_keyword(tokens, form),
                            1,
                            is_schema_enum_properties,
                            is_schema_enum_declarations)};
    RETURN_IF_ERROR(fields);

    for (auto const declaration : fields->declarations()) {
        if (forms.head_keyword(tokens, declaration) == LanguageKeyword::value) {
            auto value_result{read_fields(
                declaration, LanguageKeyword::value, 1, is_schema_enumerator_properties)};
            RETURN_IF_ERROR(value_result);
            auto const value{std::move(*value_result)};
            ASSIGN_OR_RETURN(values.emplace_back(), analyze_enumerator(value));
        }
    }

    auto& records{declarations.enums};
    auto const record_id{records.append()};
    ASSIGN_OR_RETURN(records.name[record_id], identifier(fields->positional(0), "enum name"));
    ASSIGN_OR_RETURN(records.description[record_id], optional_string(*fields, P::description));
    if (auto const description{records.description[record_id]}) {
        auto const text{sources.strings().view(*description)};
        if (text.find_first_of("\r\n") != std::string_view::npos || text.ends_with('\\')) {
            return err<Result>(
                diagnostics.add<DiagnosticKind::enum_description_must_fit_on_one_comment_line>(
                    forms.token_span(tokens, fields->positional(0))));
        }
    }

    records.values[record_id] = declarations.range(values);
    auto identifier_list_or_result{
        optional_list(*fields, P::contiguous_groups, &SchemaAnalyzer::symbol)};
    RETURN_IF_ERROR(identifier_list_or_result);
    records.contiguous_groups[record_id] =
        declarations.range(std::move(*identifier_list_or_result));
    ASSIGN_OR_RETURN(records.count[record_id],
                     optional_string(*fields, P::count, &SchemaAnalyzer::symbol));
    ASSIGN_OR_RETURN(records.cpp_projection[record_id], analyze_projections(*fields, record_id));
    if (auto value{fields->optional(P::bit_width)}) {
        ASSIGN_OR_RETURN(records.bit_width[record_id], width(*value, "enum bit width"));
    }
    records.signedness[record_id] = schema::EnumSignedness::unspecified;
    if (auto const signedness{fields->optional(P::signed_)}) {
        auto boolean_result{
            evaluator.boolean(diagnostics, sources, tokens, forms, *signedness, "signed")};
        RETURN_IF_ERROR(boolean_result);
        records.signedness[record_id] =
            (*boolean_result) ? schema::EnumSignedness::signed_ : schema::EnumSignedness::unsigned_;
    }

    ASSIGN_OR_RETURN(records.enum_array[record_id], boolean_or(*fields, P::enum_array));
    ASSIGN_OR_RETURN(records.helpers[record_id],
                     keywords(*fields, P::helpers, is_schema_enum_helper));
    return ok<Result>(record_id);
}

auto SchemaAnalyzer::analyze_facade_target_storage(FormId const form) -> ErrorOr<bool> {
    using Result = ErrorOr<bool>;

    auto value_result{forms.text(diagnostics, sources, tokens, form, "facade target storage")};
    RETURN_IF_ERROR(value_result);
    auto const value{std::string{*value_result}};
    if (tokens.keyword(forms.token(form)) == LanguageKeyword::pointer) {
        return ok<Result>(false);
    }

    if (tokens.keyword(forms.token(form)) == LanguageKeyword::reference) {
        return ok<Result>(true);
    }

    return err<Result>(diagnostics.add<DiagnosticKind::expected_pointer_or_reference_got>(
        forms.token_span(tokens, form), value));
}

auto SchemaAnalyzer::analyze_facade_access(Fields const& fields,
                                           LanguageKeyword const key,
                                           LanguageKeyword const fallback)
    -> ErrorOr<LanguageKeyword> {
    using Result = ErrorOr<LanguageKeyword>;

    auto const form{fields.optional(key)};
    if (form) {
        return keyword(*form, to_serialized_string(key), is_cpp_access);
    }
    return ok<Result>(fallback);
}

auto SchemaAnalyzer::analyze_facade_method(FormId const form,
                                           std::optional<LanguageKeyword> const access)
    -> ErrorOr<FacadeMethodId> {
    using Result = ErrorOr<FacadeMethodId>;

    auto method_result{read_fields(form,
                                   LanguageKeyword::method,
                                   2,
                                   is_schema_facade_method_properties,
                                   is_schema_callable_declarations)};
    RETURN_IF_ERROR(method_result);
    auto const method{std::move(*method_result)};

    std::vector<ParameterId> parameters;
    for (auto const parameter : method.declarations()) {
        ASSIGN_OR_RETURN(parameters.emplace_back(), analyze_parameter(parameter));
    }

    auto& records{declarations.facade_methods};
    auto const id{records.append()};
    ASSIGN_OR_RETURN(records.name[id], identifier(method.positional(0), "facade method name"));
    ASSIGN_OR_RETURN(records.return_type[id], analyze_type_ref(method.positional(1)));
    records.parameters[id] = declarations.range(parameters);
    ASSIGN_OR_RETURN(records.is_const[id], boolean_or(method, P::const_));
    ASSIGN_OR_RETURN(records.is_noexcept[id], boolean_or(method, P::noexcept_));
    ASSIGN_OR_RETURN(records.target_name[id],
                     optional_string(method, P::target_name, &SchemaAnalyzer::symbol));
    records.access[id] = access;
    return ok<Result>(id);
}

auto SchemaAnalyzer::analyze_facade_friend_kind(Fields const& fields) -> ErrorOr<LanguageKeyword> {
    using Result = ErrorOr<LanguageKeyword>;

    auto const form{fields.optional(P::friend_kind)};
    if (!form) {
        return ok<Result>(LanguageKeyword::class_);
    }

    auto keyword_result{keyword(*form, "friend kind", is_cpp_record_kind)};
    RETURN_IF_ERROR(keyword_result);
    return ok<Result>(*keyword_result);
}

auto SchemaAnalyzer::analyze_facade(FormId const form) -> ErrorOr<DeclarationHandle> {
    using Result = ErrorOr<DeclarationHandle>;

    auto fields{read_fields(form,
                            LanguageKeyword::facade,
                            3,
                            is_schema_facade_properties,
                            is_schema_facade_declarations)};
    RETURN_IF_ERROR(fields);

    std::vector<FacadeMethodId> methods;
    for (auto const declaration : fields->declarations()) {
        auto const head{forms.head_keyword(tokens, declaration)};
        if (head == LanguageKeyword::method) {
            ASSIGN_OR_RETURN(methods.emplace_back(), analyze_facade_method(declaration));
            continue;
        }

        auto const access{*head};
        auto group_result{read_fields(
            declaration, *head, 0, nullptr, is_schema_facade_access_section_declarations)};
        RETURN_IF_ERROR(group_result);
        auto const group{std::move(*group_result)};

        for (auto const method : group.declarations()) {
            ASSIGN_OR_RETURN(methods.emplace_back(), analyze_facade_method(method, access));
        }
    }

    auto reference_target{false};
    if (auto const value{fields->optional(P::target_storage)}) {
        ASSIGN_OR_RETURN(reference_target, analyze_facade_target_storage(*value));
    }

    auto& records{declarations.facades};
    auto const record_id{records.append()};
    ASSIGN_OR_RETURN(records.name[record_id], identifier(fields->positional(0), "facade name"));
    ASSIGN_OR_RETURN(records.target_type[record_id], analyze_type_ref(fields->positional(1)));
    ASSIGN_OR_RETURN(records.target_member_name[record_id],
                     identifier(fields->positional(2), "facade target member name"));
    records.methods[record_id] = declarations.range(methods);
    auto cpp_lines_or_result{cpp_lines_or(*fields, P::validation)};
    RETURN_IF_ERROR(cpp_lines_or_result);
    records.validation_lines[record_id] = declarations.range(std::move(*cpp_lines_or_result));
    auto identifier_list_or_result{
        optional_list(*fields, P::validation_dependencies, &SchemaAnalyzer::symbol)};
    RETURN_IF_ERROR(identifier_list_or_result);
    records.validation_dependencies[record_id] =
        declarations.range(std::move(*identifier_list_or_result));
    ASSIGN_OR_RETURN(records.export_specifier[record_id], analyze_export_specifier(*fields));
    ASSIGN_OR_RETURN(records.bind_access[record_id],
                     analyze_facade_access(*fields, P::bind_access, LanguageKeyword::public_));
    ASSIGN_OR_RETURN(records.method_access[record_id],
                     analyze_facade_access(*fields, P::method_access, LanguageKeyword::public_));
    ASSIGN_OR_RETURN(records.target_access[record_id],
                     analyze_facade_access(*fields, P::target_access, LanguageKeyword::private_));
    auto text_id_list_or_result{optional_list(*fields, P::friends)};
    RETURN_IF_ERROR(text_id_list_or_result);
    records.friends[record_id] = declarations.range(std::move(*text_id_list_or_result));
    ASSIGN_OR_RETURN(records.friend_kind[record_id], analyze_facade_friend_kind(*fields));
    ASSIGN_OR_RETURN(records.definitions_in_source[record_id],
                     boolean_or(*fields, P::definitions_in_source));
    records.reference_target[record_id] = reference_target;
    return ok<Result>(record_id);
}

auto SchemaAnalyzer::analyze_control(FormId const form) -> ErrorOr<SettingControlId> {
    using Result = ErrorOr<SettingControlId>;

    auto fields{read_fields(form, LanguageKeyword::control, 1, is_schema_control_properties)};
    RETURN_IF_ERROR(fields);

    auto keyword_result{
        keyword(fields->positional(0), "setting control kind", is_schema_setting_control)};
    RETURN_IF_ERROR(keyword_result);
    auto const kind{*keyword_result};
    auto optional_number = [&](LanguageKeyword const key) -> ErrorOr<std::optional<double>> {
        using Result = ErrorOr<std::optional<double>>;

        auto const value{fields->optional(key)};
        if (!value) {
            return ok<Result>(std::nullopt);
        }
        auto const name{to_serialized_string(key)};
        if (kind == LanguageKeyword::integer_range) {
            auto bounded_integer_result{
                evaluator.bounded_integer(diagnostics, sources, tokens, forms, *value, name)};
            RETURN_IF_ERROR(bounded_integer_result);
            return ok<Result>(*bounded_integer_result);
        }
        auto number_result{evaluator.number(diagnostics, sources, tokens, forms, *value, name)};
        RETURN_IF_ERROR(number_result);
        return ok<Result>(*number_result);
    };
    auto& records{declarations.setting_controls};
    auto const record_id{records.append()};
    records.kind[record_id] = kind;
    ASSIGN_OR_RETURN(records.options_provider[record_id],
                     optional_string(*fields, P::options_provider, &SchemaAnalyzer::identifier));
    ASSIGN_OR_RETURN(
        records.availability_provider[record_id],
        optional_string(*fields, P::availability_provider, &SchemaAnalyzer::identifier));
    ASSIGN_OR_RETURN(records.minimum[record_id], optional_number(P::min));
    ASSIGN_OR_RETURN(records.maximum[record_id], optional_number(P::max));
    ASSIGN_OR_RETURN(records.step[record_id], optional_number(P::step));
    ASSIGN_OR_RETURN(records.custom_row[record_id],
                     optional_string(*fields, P::custom_row, &SchemaAnalyzer::identifier));
    return ok<Result>(record_id);
}

auto SchemaAnalyzer::resolve_settings_storage(FormId form,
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
                return ok<Result>(ResolvedSettingsStorage{id, owner});
            }
        }
    }

    return err<Result>(
        diagnostics
            .add<DiagnosticKind::declare_the_settings_storage_record_before_the_settings_module>(
                forms.token_span(tokens, form)));
}

auto SchemaAnalyzer::analyze_setting(FormId const form,
                                     DeclarationHandle storage,
                                     std::optional<StringId> scope) -> ErrorOr<SettingId> {
    using Result = ErrorOr<SettingId>;

    auto fields{read_fields(form,
                            LanguageKeyword::setting,
                            2,
                            is_schema_setting_properties,
                            is_schema_setting_declarations)};
    RETURN_IF_ERROR(fields);

    if (fields->declarations().size() != 1) {
        return err<Result>(
            diagnostics.add<DiagnosticKind::setting_requires_exactly_one_control_declaration>(
                forms.token_span(tokens, form)));
    }

    auto& records{declarations.settings};
    auto const record_id{records.append()};
    ASSIGN_OR_RETURN(records.name[record_id], identifier(fields->positional(0), "setting name"));
    ASSIGN_OR_RETURN(
        records.label[record_id],
        forms.text_id(diagnostics, sources, tokens, fields->positional(1), "setting label"));
    ASSIGN_OR_RETURN(records.tooltip[record_id], optional_string(*fields, P::tooltip));
    auto required_result{fields->required(diagnostics, P::category)};
    RETURN_IF_ERROR(required_result);
    ASSIGN_OR_RETURN(records.category[record_id], identifier(*required_result, "setting category"));
    auto const groups{declarations.items(declarations.records.members[storage])};
    auto const& children{declarations.child_occurrences};
    auto const group{std::ranges::find(groups,
                                       records.category[record_id],
                                       [&](ChildOccurrenceId id) { return children.name[id]; })};
    if (group == groups.end()) {
        return err<Result>(
            diagnostics.add<DiagnosticKind::setting_category_has_no_matching_state_record_member>(
                forms.token_span(tokens, form)));
    }

    auto const group_type{declarations.type_refs.unprefixed(children.type[*group])};
    auto category_record_result{resolve_settings_storage(form, group_type, scope)};
    RETURN_IF_ERROR(category_record_result);
    auto const category_record{category_record_result->record};
    std::optional<ChildOccurrenceId> member;
    auto bind = [&](ChildOccurrenceId field,
                    std::optional<StringId> packed_storage) -> DiagnosticId {
        if (children.name[field] != records.name[record_id]) {
            return {};
        }
        if (member) {
            return diagnostics.add<DiagnosticKind::setting_matches_multiple_state_record_members>(
                forms.token_span(tokens, form));
        }
        member = field;
        records.packed_storage[record_id] = packed_storage;
        return {};
    };
    for (auto const field : declarations.items(declarations.records.members[category_record])) {
        if (children.member_visibility[field] == MemberVisibility::inline_members) {
            auto const type{declarations.type_refs.unprefixed(children.type[field])};
            auto nested_result{resolve_settings_storage(form, type, scope)};
            RETURN_IF_ERROR(nested_result);
            auto const nested{nested_result->record};
            for (auto const logical : declarations.items(declarations.records.members[nested])) {
                RETURN_IF_ERROR(bind(logical, children.name[field]));
            }
        } else {
            RETURN_IF_ERROR(bind(field, std::nullopt));
        }
    }
    if (!member) {
        return err<Result>(
            diagnostics.add<DiagnosticKind::setting_has_no_matching_state_record_member>(
                forms.token_span(tokens, form)));
    }

    records.value_type[record_id] = children.type[*member];
    if (fields->optional(P::device).has_value()) {
        ASSIGN_OR_RETURN(
            records.device[record_id],
            keyword(*fields->optional(P::device), "setting device", is_schema_setting_device));
    } else {
        records.device[record_id] = LanguageKeyword::shared;
    }
    ASSIGN_OR_RETURN(records.control[record_id], analyze_control(fields->declarations().front()));
    return ok<Result>(record_id);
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

auto SchemaAnalyzer::analyze_record_member(FormId const form, bool packed, bool projected)
    -> ErrorOr<ChildOccurrenceId> {
    using Result = ErrorOr<ChildOccurrenceId>;

    auto fields{read_fields(form,
                            LanguageKeyword::member,
                            2,
                            is_schema_record_member_properties,
                            is_schema_member_declarations)};
    RETURN_IF_ERROR(fields);

    auto const count{fields->optional(P::count)};
    std::optional<SemanticRelationId> relationship;
    std::optional<bool> exclude;
    for (auto const declaration : fields->declarations()) {
        if (forms.head_keyword(tokens, declaration) == P::s7) {
            if (!projected) {
                return err<Result>(
                    diagnostics.add<DiagnosticKind::member_s7_requires_an_s7_projection>(
                        forms.token_span(tokens, declaration)));
            }
            if (exclude) {
                return err<Result>(
                    diagnostics.add<DiagnosticKind::only_one_member_s7_form_is_permitted>(
                        forms.token_span(tokens, declaration)));
            }
            auto options_result{read_fields(declaration, P::s7, 0, is_schema_member_s7_properties)};
            RETURN_IF_ERROR(options_result);
            auto const options{std::move(*options_result)};

            auto required_result{options.required(diagnostics, P::exclude)};
            RETURN_IF_ERROR(required_result);
            ASSIGN_OR_RETURN(exclude,
                             evaluator.boolean(
                                 diagnostics, sources, tokens, forms, *required_result, "exclude"));
            continue;
        }
        if (relationship) {
            return err<Result>(
                diagnostics.add<DiagnosticKind::member_may_have_only_one_relationship>(
                    forms.token_span(tokens, declaration)));
        }
        ASSIGN_OR_RETURN(relationship, analyze_relation(declaration));
    }

    auto& records{declarations.child_occurrences};
    auto const record_id{records.append()};
    ASSIGN_OR_RETURN(records.name[record_id],
                     identifier(fields->positional(0), "record member name"));
    ASSIGN_OR_RETURN(records.type[record_id], analyze_type_ref(fields->positional(1)));
    if (count) {
        ASSIGN_OR_RETURN(records.count[record_id], unsigned_integer(*count, "record member count"));
        if (records.count[record_id] == 0) {
            return err<Result>(diagnostics.add<DiagnosticKind::count_must_be_greater_than_zero>(
                forms.token_span(tokens, *count), "record member"));
        }
    }
    records.relationship[record_id] = relationship;
    if (auto const key{fields->optional(P::enum_accessor)}) {
        if (!forms.is_list(tokens, *key) || forms.children(*key).size() != 2) {
            return err<Result>(
                diagnostics.add<DiagnosticKind::expected_enum_accessor_enum_enumerator>(
                    forms.token_span(tokens, *key)));
        }

        auto const parts{forms.children(*key)};
        if (forms.is_list(tokens, parts[0]) || !tokens.reference_name(forms.token(parts[0]))) {
            return err<Result>(diagnostics.add<DiagnosticKind::expected_a_lispb_enum_reference>(
                forms.token_span(tokens, parts[0])));
        }
        auto analyze_type_ref_result2{analyze_type_ref(parts[0])};
        RETURN_IF_ERROR(analyze_type_ref_result2);
        auto identifier_result2{identifier(parts[1], "accessor enumerator")};
        RETURN_IF_ERROR(identifier_result2);
        records.enum_accessor[record_id] =
            EnumAccessorKey{*analyze_type_ref_result2, *identifier_result2};
    }
    auto analyze_initializer_result{analyze_initializer(*fields, P::member)};
    RETURN_IF_ERROR(analyze_initializer_result);
    if (packed) {
        if (auto const value{fields->optional(P::default_)}) {
            ASSIGN_OR_RETURN(
                records.packed_default[record_id],
                evaluator.integer(diagnostics, sources, tokens, forms, *value, "member default"));
        }
    } else if (auto const value{*analyze_initializer_result}) {
        records.initializer[record_id] = *value;
    }

    auto boolean_or_result{boolean_or(*fields, P::inline_members)};
    RETURN_IF_ERROR(boolean_or_result);
    if (*boolean_or_result) {
        if (exclude) {
            return err<Result>(diagnostics.add<DiagnosticKind::member_s7_requires_a_named_field>(
                forms.token_span(tokens, form)));
        }
        records.member_visibility[record_id] = MemberVisibility::inline_members;
    }

    auto& s7{records.s7[record_id]};
    s7.flags.set_exclude(exclude.value_or(false));
    auto boolean_or_result2{boolean_or(*fields, P::nonzero)};
    RETURN_IF_ERROR(boolean_or_result2);
    s7.flags.set_nonzero(*boolean_or_result2);
    auto boolean_or_result3{boolean_or(*fields, P::positive)};
    RETURN_IF_ERROR(boolean_or_result3);
    s7.flags.set_positive(*boolean_or_result3);
    auto boolean_or_result4{boolean_or(*fields, P::nonnegative)};
    RETURN_IF_ERROR(boolean_or_result4);
    s7.flags.set_nonnegative(*boolean_or_result4);
    auto boolean_or_result5{boolean_or(*fields, P::finite)};
    RETURN_IF_ERROR(boolean_or_result5);
    s7.flags.set_finite(*boolean_or_result5);
    auto boolean_or_result6{boolean_or(*fields, P::nonempty)};
    RETURN_IF_ERROR(boolean_or_result6);
    s7.flags.set_nonempty(*boolean_or_result6);
    auto bound = [&](LanguageKeyword key) -> ErrorOr<S7Bound> {
        using Result = ErrorOr<S7Bound>;

        auto const operand{fields->optional(key)};
        if (!operand) {
            return ok<Result>(S7Bound{});
        }
        auto id_result{evaluator.evaluate(diagnostics, sources, tokens, forms, *operand)};
        RETURN_IF_ERROR(id_result);
        auto const id{*id_result};
        if (evaluator.is_float(id)) {
            return ok<Result>(
                S7Bound{.kind = BoundKind::float64, .float64 = evaluator.float_as_double(id)});
        }
        if (id.kind() != ValueKind::integer) {
            return err<Result>(diagnostics.add<DiagnosticKind::expected_a_numeric_bound>(
                forms.token_span(tokens, *operand)));
        }
        auto const integer{evaluator.integer(id)};
        if (integer.negative && !packed_integer_as_signed(integer)) {
            return err<Result>(
                diagnostics.add<DiagnosticKind::s7_integer_bound_is_below_the_signed_64_bit_range>(
                    forms.token_span(tokens, *operand)));
        }
        return ok<Result>(S7Bound{.kind = BoundKind::integer, .integer = integer});
    };
    ASSIGN_OR_RETURN(s7.minimum, bound(P::minimum));
    ASSIGN_OR_RETURN(s7.maximum, bound(P::maximum));
    if (s7.minimum.kind != BoundKind::absent && s7.maximum.kind != BoundKind::absent &&
        bound_exceeds(s7.minimum, s7.maximum)) {
        return err<Result>(diagnostics.add<DiagnosticKind::s7_field_minimum_exceeds_maximum>(
            forms.token_span(tokens, form)));
    }

    return ok<Result>(record_id);
}

auto SchemaAnalyzer::analyze_record(FormId const form, LanguageKeyword const kind)
    -> ErrorOr<DeclarationHandle> {
    using Result = ErrorOr<DeclarationHandle>;

    auto fields{
        read_fields(form, kind, 1, is_schema_record_properties, is_schema_record_declarations)};
    RETURN_IF_ERROR(fields);

    auto comparison{LanguageKeyword::none};
    if (auto const value{fields->optional(P::comparison)}) {
        ASSIGN_OR_RETURN(comparison, keyword(*value, "record comparison", is_schema_comparison));
        if (comparison == LanguageKeyword::none) {
            return err<Result>(diagnostics.add<DiagnosticKind::expected_equality_or_three_way>(
                forms.token_span(tokens, *value)));
        }
    }

    std::vector<FunctionSchemaId> functions;
    std::vector<ChildOccurrenceId> members;
    std::vector<RecordGroup> groups;
    auto& records{declarations.records};
    auto const record_id{records.append()};
    ASSIGN_OR_RETURN(records.name[record_id], identifier(fields->positional(0), "record name"));
    ASSIGN_OR_RETURN(records.cpp_projection[record_id], analyze_projections(*fields, record_id));
    auto const packed{kind == LanguageKeyword::packed_record};
    records.packed[record_id] = packed;
    auto const projected{records.s7_projection[record_id].has_value()};

    members.reserve(fields->declarations().size());
    for (auto const declaration : fields->declarations()) {
        if (forms.head_keyword(tokens, declaration) == LanguageKeyword::function) {
            ASSIGN_OR_RETURN(functions.emplace_back(), analyze_function(declaration));
        } else if (forms.head_keyword(tokens, declaration) == LanguageKeyword::member) {
            ASSIGN_OR_RETURN(members.emplace_back(),
                             analyze_record_member(declaration, packed, projected));
        } else if (forms.head_keyword(tokens, declaration) == P::constructor) {
            if (!projected) {
                return err<Result>(
                    diagnostics.add<DiagnosticKind::constructor_requires_an_s7_projection>(
                        forms.token_span(tokens, declaration)));
            }
            auto& constructor{records.constructor[record_id]};
            if (constructor.mode != ConstructorMode::inferred) {
                return err<Result>(diagnostics.add<DiagnosticKind::duplicate_record_constructor>(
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
                auto name_result{identifier(argument, "constructor argument")};
                RETURN_IF_ERROR(name_result);
                auto const name{*name_result};
                if (std::ranges::contains(names, name)) {
                    return err<Result>(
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
                return err<Result>(diagnostics.add<DiagnosticKind::expected_group_name_member>(
                    forms.token_span(tokens, declaration)));
            }

            std::vector<StringId> names;
            for (auto const member : parts.subspan(2)) {
                ASSIGN_OR_RETURN(names.emplace_back(), identifier(member, "record group member"));
            }
            auto identifier_result3{identifier(parts[1], "record group name")};
            RETURN_IF_ERROR(identifier_result3);
            groups.push_back({*identifier_result3, declarations.range(names)});
        }
    }

    records.members[record_id] = declarations.range(members);
    records.groups[record_id] = declarations.range(groups);

    if (auto const bits{fields->optional(P::bits)}) {
        ASSIGN_OR_RETURN(records.bits[record_id], width(*bits, "record bits"));
    }

    if (auto const invalid{fields->optional(P::invalid_value)}) {
        ASSIGN_OR_RETURN(records.invalid_value[record_id],
                         unsigned_integer(*invalid, "invalid value"));
    }

    if (auto const order{fields->optional(P::bit_order)}) {
        ASSIGN_OR_RETURN(records.bit_order[record_id],
                         keyword(*order, "bit order", is_schema_bit_order));
    }

    ASSIGN_OR_RETURN(records.export_specifier[record_id], analyze_export_specifier(*fields));
    records.comparison[record_id] = comparison;
    ASSIGN_OR_RETURN(records.constraint_policy[record_id],
                     optional_string(*fields, P::constraint_policy, &SchemaAnalyzer::symbol));
    ASSIGN_OR_RETURN(records.generate_member_names[record_id],
                     boolean_or(*fields, P::generate_member_names));
    records.functions[record_id] = declarations.range(functions);
    return ok<Result>(record_id);
}

auto SchemaAnalyzer::analyze_tagged_union(FormId const form) -> ErrorOr<DeclarationHandle> {
    using Result = ErrorOr<DeclarationHandle>;

    auto fields{read_fields(form,
                            LanguageKeyword::tagged_union,
                            1,
                            is_schema_tagged_union_properties,
                            is_schema_tagged_union_declarations)};
    RETURN_IF_ERROR(fields);

    auto& unions{declarations.tagged_unions};
    auto const id{unions.append()};
    ASSIGN_OR_RETURN(unions.name[id], identifier(fields->positional(0), "tagged union name"));
    ASSIGN_OR_RETURN(unions.cpp_projection[id], analyze_projections(*fields, id));
    ASSIGN_OR_RETURN(unions.export_specifier[id], analyze_export_specifier(*fields));
    if (auto const bits{fields->optional(P::bits)}) {
        ASSIGN_OR_RETURN(unions.bits[id], width(*bits, "tagged union bits"));
    }

    std::optional<FormId> tag_form;
    std::vector<ChildOccurrenceId> cases;
    std::vector<EnumeratorId> values;
    for (auto const declaration : fields->declarations()) {
        auto const head{forms.head_keyword(tokens, declaration)};
        if (head == LanguageKeyword::tag) {
            if (tag_form) {
                return err<Result>(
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
                               tokens.kind(forms.token(parts[2])) != TokenKind::attribute};
        auto alternative_result{read_fields(declaration,
                                            LanguageKeyword::case_,
                                            has_payload ? 2U : 1U,
                                            is_schema_enumerator_properties)};
        RETURN_IF_ERROR(alternative_result);
        auto const alternative{std::move(*alternative_result)};
        auto value_result{analyze_enumerator(alternative)};
        RETURN_IF_ERROR(value_result);
        auto const value{*value_result};
        values.push_back(value);
        auto& children{declarations.child_occurrences};
        auto const child{children.append()};
        children.name[child] = declarations.enumerators.name[value];
        if (has_payload) {
            ASSIGN_OR_RETURN(children.type[child], analyze_type_ref(alternative.positional(1)));
        }
        cases.push_back(child);
    }

    if (cases.empty()) {
        return err<Result>(diagnostics.add<DiagnosticKind::tagged_union_requires_at_least_one_case>(
            forms.token_span(tokens, form)));
    }
    unions.case_values[id] = declarations.range(values);
    auto& enums{declarations.enums};
    DeclarationHandle tag{};
    if (tag_form) {
        ASSIGN_OR_RETURN(tag, analyze_enum(*tag_form, std::move(values)));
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
    return ok<Result>(id);
}

auto SchemaAnalyzer::analyze_integer_scalar(FormId const form) -> ErrorOr<DeclarationHandle> {
    using Result = ErrorOr<DeclarationHandle>;

    auto fields{read_fields(form,
                            LanguageKeyword::integer_scalar,
                            1,
                            is_schema_integer_scalar_properties,
                            is_schema_integer_scalar_declarations)};
    RETURN_IF_ERROR(fields);

    std::optional<BitWidth> bit_width;
    if (auto value{fields->optional(P::bit_width)}) {
        ASSIGN_OR_RETURN(bit_width, width(*value, "integer scalar bit width"));
    }
    std::vector<PackedNamedCodeId> named_codes;
    named_codes.reserve(fields->declarations().size());
    std::optional<SemanticRelationId> relationship;
    for (auto const declaration : fields->declarations()) {
        if (forms.head_keyword(tokens, declaration) == LanguageKeyword::projections) {
            continue;
        }

        if (forms.head_keyword(tokens, declaration) == LanguageKeyword::relation) {
            if (relationship.has_value()) {
                return err<Result>(
                    diagnostics.add<DiagnosticKind::integer_scalar_may_have_only_one_relationship>(
                        forms.token_span(tokens, declaration)));
            }
            ASSIGN_OR_RETURN(relationship, analyze_relation(declaration));
            continue;
        }

        auto code_result{
            read_fields(declaration, LanguageKeyword::code, 1, is_schema_integer_code_properties)};
        RETURN_IF_ERROR(code_result);
        auto const code{std::move(*code_result)};

        {
            auto& records{declarations.packed_named_codes};
            auto const record_id{records.append()};
            ASSIGN_OR_RETURN(records.name[record_id],
                             identifier(code.positional(0), "integer scalar code name"));
            auto required_result{code.required(diagnostics, P::value)};
            RETURN_IF_ERROR(required_result);
            ASSIGN_OR_RETURN(records.value[record_id],
                             evaluator.integer(diagnostics,
                                               sources,
                                               tokens,
                                               forms,
                                               *required_result,
                                               "integer scalar code value"));
            ASSIGN_OR_RETURN(records.sentinel[record_id], boolean_or(code, P::sentinel));
            named_codes.push_back(record_id);
        }
    }

    auto& records{declarations.integer_scalars};
    auto const record_id{records.append()};
    ASSIGN_OR_RETURN(records.name[record_id],
                     identifier(fields->positional(0), "integer scalar name"));
    auto signedness_result{boolean_or(*fields, P::signed_)};
    RETURN_IF_ERROR(signedness_result);
    auto const signedness{*signedness_result};
    records.signedness[record_id] = signedness;
    auto const minimum_form{fields->optional(P::minimum)};
    auto const maximum_form{fields->optional(P::maximum)};
    if (!bit_width && (!minimum_form || !maximum_form)) {
        return err<Result>(
            diagnostics
                .add<DiagnosticKind::integer_scalar_requires_bit_width_or_both_minimum_and_maximum>(
                    forms.token_span(tokens, form)));
    }

    auto const width{bit_width ? bit_width->get() : 64U};
    auto const magnitude_bits{width - (signedness ? 1U : 0U)};
    auto const maximum{magnitude_bits == 64 ? std::numeric_limits<std::uint64_t>::max()
                                            : (std::uint64_t{1} << magnitude_bits) - 1};
    if (minimum_form) {
        ASSIGN_OR_RETURN(
            records.minimum_value[record_id],
            evaluator.integer(
                diagnostics, sources, tokens, forms, *minimum_form, "integer scalar minimum"));
    } else {
        records.minimum_value[record_id] = PackedIntegerValue::from_parts(
            signedness, signedness ? std::uint64_t{1} << magnitude_bits : 0);
    }
    if (maximum_form) {
        ASSIGN_OR_RETURN(
            records.maximum_value[record_id],
            evaluator.integer(
                diagnostics, sources, tokens, forms, *maximum_form, "integer scalar maximum"));
    } else {
        records.maximum_value[record_id] = PackedIntegerValue{maximum};
    }
    records.bit_width[record_id] = bit_width;
    records.named_codes[record_id] = declarations.range(named_codes);
    ASSIGN_OR_RETURN(records.operators[record_id],
                     keywords(*fields, P::operators, is_schema_scalar_operator));
    records.relationship[record_id] = relationship;
    ASSIGN_OR_RETURN(records.cpp_projection[record_id], analyze_projections(*fields, record_id));
    return ok<Result>(record_id);
}

auto SchemaAnalyzer::analyze_normal_declaration(FormId const form) -> ErrorOr<DeclarationHandle> {
    using Result = ErrorOr<DeclarationHandle>;

    auto const kind{forms.head_keyword(tokens, form)};
    if (kind) {
        switch (*kind) {
            default:
                break;
            case LanguageKeyword::enum_:
                return analyze_enum(form);
            case LanguageKeyword::enum_array:
                return analyze_enum_array(form);
            case LanguageKeyword::integer_scalar:
                return analyze_integer_scalar(form);
            case LanguageKeyword::record:
            case LanguageKeyword::packed_record:
                return analyze_record(form, *kind);
            case LanguageKeyword::tagged_union:
                return analyze_tagged_union(form);
            case LanguageKeyword::table:
                return analyze_soa(form);
            case LanguageKeyword::facade:
                return analyze_facade(form);
        }
    }

    return err<Result>(diagnostics.add<DiagnosticKind::unknown_normal_module_declaration>(
        forms.token_span(tokens, form), forms.head(sources.strings(), tokens, form)));
}

auto SchemaAnalyzer::analyze_module(FormId const form) -> ErrorOr<ModuleHandle> {
    using Result = ErrorOr<ModuleHandle>;

    auto const head{forms.head_keyword(tokens, form)};
    if (head == LanguageKeyword::schema_module) {
        auto fields_result{read_fields(form,
                                       *head,
                                       1,
                                       is_schema_schema_module_properties,
                                       is_schema_schema_module_declarations)};
        RETURN_IF_ERROR(fields_result);
        auto const fields{std::move(*fields_result)};

        auto& modules{declarations.normal_modules};
        auto const module{modules.append()};
        ASSIGN_OR_RETURN(modules.settings[module], analyze_module_settings(fields));
        ASSIGN_OR_RETURN(modules.s7_constructors[module], boolean_or(fields, P::s7_constructors));
        std::vector<DeclarationHandle> module_declarations;
        DiagnosticId first_error{};
        for (auto const declaration_id : fields.declarations()) {
            auto analyze_item = [&]() -> DiagnosticId {
                using Result = DiagnosticId;

                auto const declaration{declaration_id};
                ASSIGN_OR_RETURN(module_declarations.emplace_back(),
                                 analyze_normal_declaration(declaration));
                return {};
            };
            if (auto failure{analyze_item()}; failure.value && !first_error.value) {
                first_error = failure;
            }
        }

        if (first_error.value) {
            return err<Result>(FailureId::make(first_error));
        }

        modules.declarations[module] = declarations.range(module_declarations);
        return ok<Result>(module);
    }

    if (head == LanguageKeyword::settings_module) {
        auto fields_result2{read_fields(form,
                                        *head,
                                        1,
                                        is_schema_settings_module_properties,
                                        is_schema_settings_module_declarations)};
        RETURN_IF_ERROR(fields_result2);
        auto const fields{std::move(*fields_result2)};

        auto storage_form_result{fields.required(diagnostics, P::storage)};
        RETURN_IF_ERROR(storage_form_result);
        auto const storage_form{*storage_form_result};
        auto storage_id_result{symbol(storage_form, "settings storage record")};
        RETURN_IF_ERROR(storage_id_result);
        auto const storage_id{*storage_id_result};
        auto const* storage_ref{tokens.reference_name(forms.token(storage_form))};
        auto const storage{storage_ref ? canonical_name(sources.strings(), storage_ref->spelling)
                                       : storage_id};
        auto optional_identifier_result{
            optional_string(fields, P::namespace_, &SchemaAnalyzer::symbol)};
        RETURN_IF_ERROR(optional_identifier_result);
        auto resolve_settings_storage_result{
            resolve_settings_storage(form, storage, *optional_identifier_result)};
        RETURN_IF_ERROR(resolve_settings_storage_result);
        auto const [state, owner]{*resolve_settings_storage_result};
        std::vector<SettingCategoryId> categories;
        std::vector<SettingId> settings;
        DiagnosticId first_error{};
        for (auto const declaration_id : fields.declarations()) {
            auto analyze_item = [&]() -> DiagnosticId {
                using Result = DiagnosticId;

                auto const declaration{declaration_id};
                if (forms.head_keyword(tokens, declaration) == LanguageKeyword::category) {
                    auto category_result{read_fields(declaration, LanguageKeyword::category, 2)};
                    RETURN_IF_ERROR(category_result);
                    auto const category{std::move(*category_result)};

                    {
                        auto& records{declarations.setting_categories};
                        auto const record_id{records.append()};
                        ASSIGN_OR_RETURN(records.name[record_id],
                                         identifier(category.positional(0), "category name"));
                        ASSIGN_OR_RETURN(records.label[record_id],
                                         forms.text_id(diagnostics,
                                                       sources,
                                                       tokens,
                                                       category.positional(1),
                                                       "category label"));
                        categories.push_back(record_id);
                    }
                } else {
                    ASSIGN_OR_RETURN(
                        settings.emplace_back(),
                        analyze_setting(declaration,
                                        state,
                                        declarations.module_settings_store.namespace_name[owner]));
                }
                return {};
            };
            if (auto failure{analyze_item()}; failure.value && !first_error.value) {
                first_error = failure;
            }
        }

        if (first_error.value) {
            return err<Result>(FailureId::make(first_error));
        }

        auto& records{declarations.settings_modules};
        auto const record_id{records.append()};
        ASSIGN_OR_RETURN(records.settings[record_id], analyze_module_settings(fields));
        records.storage_module[record_id] = owner;
        records.state_name[record_id] = storage;
        ASSIGN_OR_RETURN(records.export_specifier[record_id], analyze_export_specifier(fields));
        records.categories[record_id] = declarations.range(categories);
        records.settings_list[record_id] = declarations.range(settings);
        return ok<Result>(record_id);
    }

    return err<Result>(diagnostics.add<DiagnosticKind::unknown_module_declaration>(
        forms.token_span(tokens, form), forms.head(sources.strings(), tokens, form)));
}

auto SchemaAnalyzer::analyze_external_integer(RegisteredTypes& registered, FormId const form)
    -> ErrorOr<ExternalScalarId> {
    using Result = ErrorOr<ExternalScalarId>;

    auto& decls{registered.declarations};
    auto fields{read_fields(form,
                            LanguageKeyword::integer,
                            0,
                            is_schema_external_integer_properties,
                            is_schema_external_integer_declarations)};
    RETURN_IF_ERROR(fields);

    auto required_result{fields->required(diagnostics, P::bit_width)};
    RETURN_IF_ERROR(required_result);
    auto bounded_integer_result{evaluator.bounded_integer(
        diagnostics, sources, tokens, forms, *required_result, "external integer bit width")};
    RETURN_IF_ERROR(bounded_integer_result);
    auto const width{*bounded_integer_result};
    if (width < 1 || width > 64) {
        return err<Result>(
            diagnostics.add<DiagnosticKind::external_integer_bit_width_must_be_in_the_range_1>(
                forms.token_span(tokens, form)));
    }

    auto required_result2{fields->required(diagnostics, P::signed_)};
    RETURN_IF_ERROR(required_result2);
    auto boolean_result{evaluator.boolean(
        diagnostics, sources, tokens, forms, *required_result2, "external integer signedness")};
    RETURN_IF_ERROR(boolean_result);
    auto const signedness{*boolean_result};
    auto const magnitude{std::uint64_t{1} << (width - 1)};
    auto const maximum{signedness    ? magnitude - 1
                       : width == 64 ? (std::numeric_limits<std::uint64_t>::max)()
                                     : (std::uint64_t{1} << width) - 1};
    auto minimum_value{signedness ? PackedIntegerValue::from_parts(true, magnitude)
                                  : PackedIntegerValue{0}};
    auto maximum_value{PackedIntegerValue{maximum}};
    if (auto const minimum{fields->optional(P::minimum)}) {
        ASSIGN_OR_RETURN(
            minimum_value,
            evaluator.integer(
                diagnostics, sources, tokens, forms, *minimum, "external integer minimum"));
    }

    if (auto const maximum_form{fields->optional(P::maximum)}) {
        ASSIGN_OR_RETURN(
            maximum_value,
            evaluator.integer(
                diagnostics, sources, tokens, forms, *maximum_form, "external integer maximum"));
    }

    std::vector<PackedNamedCodeId> named_codes;
    for (auto const declaration : fields->declarations()) {
        auto code_result{
            read_fields(declaration, LanguageKeyword::code, 1, is_schema_integer_code_properties)};
        RETURN_IF_ERROR(code_result);
        auto const code{std::move(*code_result)};

        {
            auto& records{decls.packed_named_codes};
            auto const record_id{records.append()};
            ASSIGN_OR_RETURN(records.name[record_id], identifier(code.positional(0), "code name"));
            auto required_result3{code.required(diagnostics, P::value)};
            RETURN_IF_ERROR(required_result3);
            ASSIGN_OR_RETURN(
                records.value[record_id],
                evaluator.integer(
                    diagnostics, sources, tokens, forms, *required_result3, "code value"));
            ASSIGN_OR_RETURN(records.sentinel[record_id], boolean_or(code, P::sentinel));
            named_codes.push_back(record_id);
        }
    }

    return ok<Result>(registered.add_integer(signedness,
                                             minimum_value,
                                             maximum_value,
                                             BitWidth::make(static_cast<std::uint8_t>(width)),
                                             decls.range(named_codes)));
}

auto SchemaAnalyzer::analyze_type_definition(FormId const form, TypeRegistry& registry)
    -> ErrorOr<TypeBinding> {
    using Result = ErrorOr<TypeBinding>;

    auto fields{read_fields(form,
                            LanguageKeyword::type,
                            1,
                            is_schema_type_definition_properties,
                            is_schema_type_definition_declarations)};
    RETURN_IF_ERROR(fields);

    ExternalScalarId semantics;
    SchemaInitializer s7_default;
    auto& cpp_types{registry.cpp_types};
    auto required_result{fields->required(diagnostics, P::spelling)};
    RETURN_IF_ERROR(required_result);
    auto text_result{forms.text(diagnostics, sources, tokens, *required_result, "type spelling")};
    RETURN_IF_ERROR(text_result);
    auto const spelling{std::string{*text_result}};
    std::vector<cpp::TypeDependencyId> dependencies;
    auto optional_text_result{optional_string(*fields, P::header)};
    RETURN_IF_ERROR(optional_text_result);
    if (auto const header{*optional_text_result}) {
        dependencies.push_back(cpp_types.dependency(spelling, sources.strings().view(*header)));
    }

    auto const type{cpp_types.intern(spelling, dependencies)};

    for (auto const declaration : fields->declarations()) {
        if (forms.head_keyword(tokens, declaration) == P::s7) {
            if (s7_default.kind != InitializerKind::absent) {
                return err<Result>(
                    diagnostics.add<DiagnosticKind::only_one_type_s7_form_is_permitted>(
                        forms.token_span(tokens, declaration)));
            }
            auto options_result{read_fields(declaration, P::s7, 0, is_schema_type_s7_properties)};
            RETURN_IF_ERROR(options_result);
            auto const options{std::move(*options_result)};

            auto value_result{analyze_initializer(options, P::s7)};
            RETURN_IF_ERROR(value_result);
            auto const value{*value_result};
            if (!value) {
                return err<Result>(diagnostics.add<DiagnosticKind::type_s7_requires_default>(
                    forms.token_span(tokens, declaration)));
            }
            s7_default = *value;
            continue;
        }
        if (semantics.kind() != ExternalScalarKind::none) {
            return err<Result>(
                diagnostics.add<DiagnosticKind::type_may_have_only_one_scalar_description>(
                    forms.token_span(tokens, declaration)));
        }

        if (forms.head_keyword(tokens, declaration) == LanguageKeyword::integer) {
            ASSIGN_OR_RETURN(semantics, analyze_external_integer(registry.registered, declaration));
        } else {
            auto float_fields_result{read_fields(declaration,
                                                 LanguageKeyword::floating_point,
                                                 0,
                                                 is_schema_external_float_properties)};
            RETURN_IF_ERROR(float_fields_result);
            auto const float_fields{std::move(*float_fields_result)};

            auto required_result2{float_fields.required(diagnostics, P::format)};
            RETURN_IF_ERROR(required_result2);
            auto keyword_result{
                keyword(*required_result2, "floating-point format", is_schema_float_format)};
            RETURN_IF_ERROR(keyword_result);
            semantics = registry.registered.add_float_format(*keyword_result);
        }
    }

    auto const id{registry.registered.append(type, semantics)};
    registry.registered.s7_defaults[registry.registered.index(id)] = s7_default;
    auto identifier_result{symbol(fields->positional(0), "type name")};
    RETURN_IF_ERROR(identifier_result);
    return ok<Result>(TypeBinding{*identifier_result, id});
}

}
