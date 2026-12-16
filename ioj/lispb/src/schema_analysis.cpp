#include "schema_analysis.h"

#include "enum_ordering.h"

#include <lispb/cpp/cpp_types.h>
#include <lispb/cpp/indices.h>
#include <lispb/diagnostics.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/schema.h>
#include <lispb/schema/declarations/child_occurrences.h>
#include <lispb/schema/declarations/cpp_projection.h>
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
#include <lispb/syntax/source_error.h>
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
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace lispb {
using lispb::Fields;
using lispb::FormId;
using P = lispb::LanguageKeyword;

namespace {
auto is_auto_width(Tokens const& tokens, Forms const& forms, FormId const form) -> bool {
    return forms.is_bare(tokens, form) &&
           tokens.keyword(forms.token(form)) == LanguageKeyword::auto_;
}

auto bounded_integer(Sources& sources,
                     Tokens& tokens,
                     Forms& forms,
                     Evaluator& evaluator,
                     FormId const form,
                     std::string_view const purpose,
                     int const minimum,
                     int const maximum) -> int {
    auto const value{evaluator.bounded_integer(sources, tokens, forms, form, purpose)};
    if (value < minimum || value > maximum) {
        sources.diagnostics().fail(
            sources,
            forms.span(tokens, form),
            std::format(
                "{} must be in the range {}..{}, got {}", purpose, minimum, maximum, value));
    }

    return value;
}
}

auto SchemaAnalyzer::optional_text_id(Sources const& sources,
                                      Tokens const& tokens,
                                      Forms const& forms,
                                      lispb::Fields const& fields,
                                      lispb::LanguageKeyword const key)
    -> std::optional<lispb::StringId> {
    auto const value{fields.optional(tokens, forms, key)};
    return value ? std::optional{forms.text_id(sources, tokens, *value, to_serialized_string(key))}
                 : std::nullopt;
}

auto SchemaAnalyzer::analyze_export_specifier(Sources const& sources,
                                              Tokens const& tokens,
                                              Forms const& forms,
                                              lispb::Fields const& fields) -> lispb::StringId {
    auto const value{fields.optional(tokens, forms, P::export_specifier)};
    if (!value) {
        return {};
    }

    auto const result{forms.identifier(sources, tokens, *value, "export specifier")};
    if (result.value == 0) {
        forms.fail(sources, tokens, *value, "export specifier cannot be empty");
    }

    return result;
}

auto SchemaAnalyzer::optional_identifier(Sources const& sources,
                                         Tokens const& tokens,
                                         Forms const& forms,
                                         lispb::Fields const& fields,
                                         lispb::LanguageKeyword const key)
    -> std::optional<lispb::StringId> {
    auto const value{fields.optional(tokens, forms, key)};
    return value
             ? std::optional{forms.identifier(sources, tokens, *value, to_serialized_string(key))}
             : std::nullopt;
}

auto SchemaAnalyzer::text_id_list(Sources const& sources,
                                  Tokens const& tokens,
                                  Forms const& forms,
                                  lispb::FormId const form,
                                  std::string_view const purpose) -> std::vector<lispb::StringId> {
    if (!forms.is_list(tokens, form)) {
        forms.fail(sources, tokens, form, std::format("{} must be a list", purpose));
    }

    std::vector<lispb::StringId> result;
    result.reserve(forms.children(form).size());
    for (auto const child : forms.children(form)) {
        result.push_back(forms.text_id(sources, tokens, child, purpose));
    }

    return result;
}

auto SchemaAnalyzer::identifier_list(Sources const& sources,
                                     Tokens const& tokens,
                                     Forms const& forms,
                                     lispb::FormId const form,
                                     std::string_view const purpose)
    -> std::vector<lispb::StringId> {
    if (!forms.is_list(tokens, form)) {
        forms.fail(sources, tokens, form, std::format("{} must be a list", purpose));
    }

    std::vector<lispb::StringId> result;
    result.reserve(forms.children(form).size());
    for (auto const child : forms.children(form)) {
        result.push_back(forms.identifier(sources, tokens, child, purpose));
    }

    return result;
}

auto SchemaAnalyzer::text_id_list_or(Sources const& sources,
                                     Tokens const& tokens,
                                     Forms const& forms,
                                     lispb::Fields const& fields,
                                     lispb::LanguageKeyword const key)
    -> std::vector<lispb::StringId> {
    auto const value{fields.optional(tokens, forms, key)};
    return value ? text_id_list(sources, tokens, forms, *value, to_serialized_string(key))
                 : std::vector<lispb::StringId>{};
}

auto SchemaAnalyzer::identifier_list_or(Sources const& sources,
                                        Tokens const& tokens,
                                        Forms const& forms,
                                        lispb::Fields const& fields,
                                        lispb::LanguageKeyword const key)
    -> std::vector<lispb::StringId> {
    auto const value{fields.optional(tokens, forms, key)};
    return value ? identifier_list(sources, tokens, forms, *value, to_serialized_string(key))
                 : std::vector<lispb::StringId>{};
}

auto SchemaAnalyzer::unsigned_integer(Sources& sources,
                                      Tokens& tokens,
                                      Forms& forms,
                                      Evaluator& evaluator,
                                      lispb::FormId const form,
                                      std::string_view const purpose) -> std::uint64_t {
    auto const value{evaluator.integer(sources, tokens, forms, form, purpose)};
    if (value.negative) {
        sources.diagnostics().fail(
            sources,
            forms.span(tokens, form),
            std::format("{} requires a nonnegative integer, got -{}", purpose, value.magnitude));
    }
    return value.magnitude;
}

auto SchemaAnalyzer::packed_integer(Sources& sources,
                                    Tokens& tokens,
                                    Forms& forms,
                                    Evaluator& evaluator,
                                    lispb::FormId const form,
                                    std::string_view const purpose) -> PackedIntegerValue {
    return evaluator.integer(sources, tokens, forms, form, purpose);
}

auto SchemaAnalyzer::optional_text(Sources const& sources,
                                   Tokens const& tokens,
                                   Forms const& forms,
                                   lispb::Fields const& fields,
                                   lispb::LanguageKeyword const key) -> std::optional<std::string> {
    auto const value{fields.optional(tokens, forms, key)};
    return !value.has_value()
             ? std::nullopt
             : std::optional<std::string>{
                   std::string{forms.text(sources, tokens, *value, to_serialized_string(key))}};
}

auto SchemaAnalyzer::cpp_lines_or(Sources const& sources,
                                  Tokens const& tokens,
                                  Forms const& forms,
                                  lispb::Fields const& fields,
                                  lispb::LanguageKeyword const key)
    -> std::vector<lispb::StringId> {
    auto const value{fields.optional(tokens, forms, key)};
    if (!value.has_value()) {
        return {};
    }

    if (tokens.kind(forms.token(*value)) != lispb::TokenKind::raw_literal) {
        return text_id_list(sources, tokens, forms, *value, to_serialized_string(key));
    }

    if (tokens.keyword(forms.token(*value)) != LanguageKeyword::cpp) {
        forms.fail(sources,
                   tokens,
                   *value,
                   std::format("{} requires a #cpp raw literal; got #{}",
                               to_serialized_string(key),
                               tokens.tag(sources.strings(), forms.token(*value))));
    }

    if (tokens.text(sources.strings(), forms.token(*value)).empty()) {
        return {};
    }

    return {tokens.text_id(forms.token(*value))};
}

auto SchemaAnalyzer::boolean_or(Sources& sources,
                                Tokens& tokens,
                                Forms& forms,
                                Evaluator& evaluator,
                                lispb::Fields const& fields,
                                lispb::LanguageKeyword const key,
                                bool const fallback) -> bool {
    auto const value{fields.optional(tokens, forms, key)};
    return value ? evaluator.boolean(sources, tokens, forms, *value, to_serialized_string(key))
                 : fallback;
}

auto SchemaAnalyzer::analyze_type_ref(Sources const& sources,
                                      Tokens const& tokens,
                                      Forms const& forms,
                                      Declarations& declarations,
                                      lispb::FormId const form) -> TypeRefId {
    auto& records{declarations.type_refs};
    auto const record_id{records.append()};
    auto name_form{form};
    if (forms.is_list(tokens, form)) {
        Fields const fields{sources, tokens, forms, form, LanguageKeyword::type_ref, 1};
        fields.validate(sources, tokens, forms, is_schema_type_ref_properties);
        name_form = fields.positional(forms, 0);
        records.suffix[record_id] =
            optional_text_id(sources, tokens, forms, fields, P::suffix).value_or(StringId{});
        records.nested[record_id] = optional_text_id(sources, tokens, forms, fields, P::nested);
    }
    records.name[record_id] = forms.identifier(sources, tokens, name_form, "type reference");
    if (auto const* reference{tokens.reference_name(forms.token(name_form))}) {
        records.logical_names.emplace(record_id, *reference);
    }
    return record_id;
}

auto SchemaAnalyzer::analyze_initializer(Sources& sources,
                                         Tokens& tokens,
                                         Forms& forms,
                                         Evaluator& evaluator,
                                         Declarations& declarations,
                                         lispb::Fields const& fields,
                                         lispb::LanguageKeyword context)
    -> std::optional<SchemaInitializer> {
    auto const form{fields.optional(tokens, forms, P::default_)};
    if (!form) {
        return {};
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
            forms.fail(sources,
                       tokens,
                       *form,
                       std::format("expected a #{} initializer", to_serialized_string(tag)));
        }
        if (context == P::s7 &&
            tokens.text(sources.strings(), forms.token(*form)).find_first_not_of(" \t\r\n") ==
                std::string_view::npos) {
            forms.fail(sources, tokens, *form, "expected a Scheme default expression");
        }
        return add(InitializerKind::target, values.texts, tokens.text_id(forms.token(*form)));
    }
    auto const id{evaluator.evaluate(sources, tokens, forms, *form)};
    switch (id.kind()) {
        case lispb::ValueKind::integer:
            return add(InitializerKind::integer, values.integers, evaluator.integer(id));
        case lispb::ValueKind::float32:
            return add(InitializerKind::float32, values.float32_values, evaluator.float32(id));
        case lispb::ValueKind::float64:
            return add(InitializerKind::float64, values.float64_values, evaluator.float64(id));
        case lispb::ValueKind::string:
            return add(InitializerKind::string, values.texts, evaluator.string(id));
        case lispb::ValueKind::boolean:
            return SchemaInitializer{InitializerKind::boolean,
                                     static_cast<std::uint32_t>(evaluator.boolean(id)),
                                     forms.span(tokens, *form)};
        case lispb::ValueKind::syntax:
            if (context == P::member && forms.is_bare(tokens, evaluator.quoted(id)) &&
                tokens.keyword(forms.token(evaluator.quoted(id))) == P::default_) {
                return SchemaInitializer{
                    InitializerKind::type_default, 0, forms.span(tokens, *form)};
            }
            forms.fail(sources,
                       tokens,
                       *form,
                       context == P::s7 ? "expected a scalar initializer or #s7 expression"
                                        : "expected a scalar initializer or #cpp expression");
    }
    std::unreachable();
}
auto SchemaAnalyzer::analyze_parameter(Sources& sources,
                                       Tokens& tokens,
                                       Forms& forms,
                                       Evaluator& evaluator,
                                       Declarations& declarations,
                                       lispb::FormId const form) -> ParameterId {
    Fields const fields{sources, tokens, forms, form, LanguageKeyword::parameter, 2};
    fields.validate(sources, tokens, forms, is_schema_parameter_properties);
    auto& records{declarations.parameters};
    auto const record_id{records.append()};
    auto const record_index{records.index(record_id)};
    records.type[record_index] =
        analyze_type_ref(sources, tokens, forms, declarations, fields.positional(forms, 1));
    records.name[record_index] =
        forms.identifier(sources, tokens, fields.positional(forms, 0), "parameter name");
    records.default_value[record_index] =
        analyze_initializer(sources, tokens, forms, evaluator, declarations, fields, P::parameter);
    records.is_pack[record_index] = boolean_or(sources, tokens, forms, evaluator, fields, P::pack);
    return record_id;
}

auto SchemaAnalyzer::analyze_function(Sources& sources,
                                      Tokens& tokens,
                                      Forms& forms,
                                      Evaluator& evaluator,
                                      Declarations& declarations,
                                      lispb::FormId const form,
                                      bool soa_owner) -> FunctionSchemaId {
    Fields const fields{sources, tokens, forms, form, *forms.head_keyword(tokens, form), 2};
    fields.validate(
        sources, tokens, forms, is_schema_function_properties, is_schema_callable_declarations);
    std::vector<ParameterId> parameters;
    for (auto const declaration : fields.declarations()) {
        parameters.push_back(
            analyze_parameter(sources, tokens, forms, evaluator, declarations, declaration));
    }

    std::optional<TypeRefId> trailing_return_type;
    if (auto const value{fields.optional(tokens, forms, P::trailing_return_type)}) {
        trailing_return_type = analyze_type_ref(sources, tokens, forms, declarations, *value);
    }

    auto const is_static{boolean_or(sources, tokens, forms, evaluator, fields, P::static_)};
    auto const is_const{boolean_or(
        sources,
        tokens,
        forms,
        evaluator,
        fields,
        P::const_,
        forms.head_keyword(tokens, form) == LanguageKeyword::view_function && !is_static)};
    if (forms.head_keyword(tokens, form) == LanguageKeyword::view_function && !is_static &&
        !is_const) {
        forms.fail(sources,
                   tokens,
                   form,
                   "view-function must be const; use mutable-view-function for a mutable receiver");
    }

    auto body_lines{cpp_lines_or(sources, tokens, forms, fields, P::body)};
    if (fields.optional(tokens, forms, P::body).has_value() && body_lines.empty()) {
        body_lines.emplace_back();
    }

    if (fields.optional(tokens, forms, P::append_columns) && !soa_owner) {
        forms.fail(sources, tokens, form, "append-columns requires an owning SOA function");
    }

    auto& records{declarations.functions};
    auto const record_id{records.append()};
    auto const record_index{records.index(record_id)};
    records.name[record_index] =
        forms.identifier(sources, tokens, fields.positional(forms, 0), "function name");
    records.return_type[record_index] =
        analyze_type_ref(sources, tokens, forms, declarations, fields.positional(forms, 1));
    records.parameters[record_index] = declarations.range(parameters);
    records.body_lines[record_index] = declarations.range(body_lines);
    if (fields.optional(tokens, forms, P::append_columns)) {
        records.append_columns[record_index] = declarations.range(
            identifier_list_or(sources, tokens, forms, fields, P::append_columns));
    }

    records.dependencies[record_index] =
        declarations.range(identifier_list_or(sources, tokens, forms, fields, P::dependencies));
    records.trailing_return_type[record_index] = trailing_return_type;
    records.is_const[record_index] = is_const;
    records.is_noexcept[record_index] =
        boolean_or(sources, tokens, forms, evaluator, fields, P::noexcept_);
    records.is_static[record_index] = is_static;
    records.is_inline[record_index] =
        boolean_or(sources, tokens, forms, evaluator, fields, P::inline_);
    records.definition_in_source[record_index] =
        boolean_or(sources, tokens, forms, evaluator, fields, P::definition_in_source);
    records.template_parameters[record_index] =
        optional_text_id(sources, tokens, forms, fields, P::template_parameters);
    records.requires_clause[record_index] =
        optional_text_id(sources, tokens, forms, fields, P::requires_);
    records.is_constexpr[record_index] =
        boolean_or(sources, tokens, forms, evaluator, fields, P::constexpr_);
    records.is_nodiscard[record_index] =
        boolean_or(sources, tokens, forms, evaluator, fields, P::nodiscard);
    return record_id;
}

auto SchemaAnalyzer::analyze_member(Sources& sources,
                                    Tokens& tokens,
                                    Forms& forms,
                                    Evaluator& evaluator,
                                    Declarations& declarations,
                                    lispb::FormId const form) -> SoaMemberId {
    Fields const fields{sources, tokens, forms, form, LanguageKeyword::member, 3};
    fields.validate(
        sources, tokens, forms, is_schema_soa_member_properties, is_schema_member_declarations);
    auto const kind{forms.keyword(sources,
                                  tokens,
                                  fields.positional(forms, 1),
                                  "SOA member kind",
                                  is_schema_soa_member_kind)};
    std::vector<SoaMaskDimensionId> mask_dimensions;
    if (auto const dimensions{fields.optional(tokens, forms, P::mask_dimensions)}) {
        if (!forms.is_list(tokens, *dimensions)) {
            forms.fail(sources, tokens, *dimensions, "mask-dimensions must be a list");
        }

        for (auto const& dimension : forms.children(*dimensions)) {
            if (!forms.is_list(tokens, dimension) || forms.children(dimension).size() != 2) {
                forms.fail(sources,
                           tokens,
                           dimension,
                           "mask dimension must contain an index name and extent expression");
            }
            {
                auto& records{declarations.soa_mask_dimensions};
                auto const record_id{records.append()};
                auto const record_index{records.index(record_id)};
                records.index_name[record_index] = forms.identifier(
                    sources, tokens, forms.children(dimension)[0], "mask dimension index name");
                records.extent[record_index] = forms.text_id(
                    sources, tokens, forms.children(dimension)[1], "mask dimension extent");
                mask_dimensions.push_back(record_id);
            }
        }
    }

    std::optional<SemanticRelationId> relationship;
    for (auto const declaration : fields.declarations()) {
        if (relationship.has_value()) {
            forms.fail(sources, tokens, declaration, "SOA member may have only one relationship");
        }
        relationship = analyze_relation(sources, tokens, forms, declarations, declaration);
    }

    auto& records{declarations.soa_members};
    auto const record_id{records.append()};
    auto const record_index{records.index(record_id)};
    records.name[record_index] =
        forms.identifier(sources, tokens, fields.positional(forms, 0), "member name");
    records.kind[record_index] = kind;
    records.type[record_index] =
        analyze_type_ref(sources, tokens, forms, declarations, fields.positional(forms, 2));
    records.equivalent_member[record_index] =
        optional_identifier(sources, tokens, forms, fields, P::equivalent_member);
    records.equivalent_accessor[record_index] =
        boolean_or(sources, tokens, forms, evaluator, fields, P::equivalent_accessor);
    records.mask_field[record_index] =
        boolean_or(sources, tokens, forms, evaluator, fields, P::mask_field);
    records.mask_dimensions[record_index] = declarations.range(mask_dimensions);
    records.relationship[record_index] = relationship;
    return record_id;
}

auto SchemaAnalyzer::analyze_soa(Sources& sources,
                                 Tokens& tokens,
                                 Forms& forms,
                                 Evaluator& evaluator,
                                 Declarations& declarations,
                                 lispb::FormId const form) -> DeclarationHandle {
    Fields const fields{sources, tokens, forms, form, LanguageKeyword::struct_, 1};
    fields.validate(sources, tokens, forms, is_schema_soa_properties, is_schema_soa_declarations);

    std::vector<SoaMemberId> members;
    std::vector<FunctionSchemaId> functions;
    std::vector<FunctionSchemaId> const_view_functions;
    std::vector<FunctionSchemaId> mutable_view_functions;
    for (auto const declaration : fields.declarations()) {
        auto const head{forms.head_keyword(tokens, declaration)};
        if (head == LanguageKeyword::member) {
            members.push_back(
                analyze_member(sources, tokens, forms, evaluator, declarations, declaration));
        } else if (head == LanguageKeyword::function) {
            functions.push_back(analyze_function(
                sources, tokens, forms, evaluator, declarations, declaration, true));
        } else if (head == LanguageKeyword::view_function) {
            const_view_functions.push_back(
                analyze_function(sources, tokens, forms, evaluator, declarations, declaration));
        } else if (head == LanguageKeyword::mutable_view_function) {
            mutable_view_functions.push_back(
                analyze_function(sources, tokens, forms, evaluator, declarations, declaration));
        }
    }

    std::optional<TypeRefId> equivalent_type;
    if (auto const value{fields.optional(tokens, forms, P::equivalent_type)}) {
        equivalent_type = analyze_type_ref(sources, tokens, forms, declarations, *value);
    }

    auto& records{declarations.soas};
    auto const record_id{records.append()};
    auto const record_index{records.index(record_id)};
    records.name[record_index] =
        forms.identifier(sources, tokens, fields.positional(forms, 0), "struct name");
    records.members[record_index] = declarations.range(members);
    records.export_specifier[record_index] =
        analyze_export_specifier(sources, tokens, forms, fields);
    records.functions[record_index] = declarations.range(functions);
    records.mutable_view_functions[record_index] = declarations.range(mutable_view_functions);
    records.using_declarations[record_index] =
        declarations.range(text_id_list_or(sources, tokens, forms, fields, P::using_declarations));
    records.equivalent_type[record_index] = equivalent_type;
    records.equivalent_constructor[record_index] =
        optional_text_id(sources, tokens, forms, fields, P::equivalent_constructor);
    records.layout_only[record_index] =
        boolean_or(sources, tokens, forms, evaluator, fields, P::layout_only);
    records.field_mask_name[record_index] =
        optional_identifier(sources, tokens, forms, fields, P::field_mask_name);
    records.field_enum_name[record_index] =
        optional_identifier(sources, tokens, forms, fields, P::field_enum_name);
    records.const_view_functions[record_index] = declarations.range(const_view_functions);
    return record_id;
}

auto SchemaAnalyzer::analyze_module_settings(Sources const& sources,
                                             Tokens const& tokens,
                                             Forms const& forms,
                                             Declarations& declarations,
                                             lispb::Fields const& fields) -> ModuleSettingsId {
    auto const source{optional_text_id(sources, tokens, forms, fields, P::source)};
    auto& records{declarations.module_settings_store};
    auto const record_id{records.append()};
    auto const record_index{records.index(record_id)};
    records.name[record_index] =
        forms.identifier(sources, tokens, fields.positional(forms, 0), "module name");
    records.header[record_index] =
        optional_text_id(sources, tokens, forms, fields, P::header).value_or(StringId{});
    records.source[record_index] = source;
    records.header_include[record_index] =
        optional_text_id(sources, tokens, forms, fields, P::header_include);
    records.namespace_name[record_index] =
        optional_identifier(sources, tokens, forms, fields, P::namespace_);
    records.prelude_lines[record_index] =
        declarations.range(cpp_lines_or(sources, tokens, forms, fields, P::prelude));
    records.epilogue_lines[record_index] =
        declarations.range(cpp_lines_or(sources, tokens, forms, fields, P::epilogue));
    return record_id;
}

auto SchemaAnalyzer::analyze_relation(Sources const& sources,
                                      Tokens const& tokens,
                                      Forms const& forms,
                                      Declarations& declarations,
                                      lispb::FormId const form) -> SemanticRelationId {
    Fields const relation{sources, tokens, forms, form, LanguageKeyword::relation, 2};
    relation.validate(sources, tokens, forms, is_schema_relation_properties);
    auto const unit{relation.optional(tokens, forms, P::unit)};
    auto& records{declarations.semantic_relations};
    auto const record_id{records.append()};
    auto const record_index{records.index(record_id)};
    records.kind[record_index] = forms.keyword(sources,
                                               tokens,
                                               relation.positional(forms, 0),
                                               "semantic relationship kind",
                                               is_schema_relation);
    records.target[record_index] =
        analyze_type_ref(sources, tokens, forms, declarations, relation.positional(forms, 1));
    records.unit[record_index] =
        !unit.has_value()
            ? std::nullopt
            : std::optional{forms.keyword(
                  sources, tokens, *unit, "semantic relation unit", is_schema_relation_unit)};
    return record_id;
}

auto SchemaAnalyzer::analyze_reserved(Sources& sources,
                                      Tokens& tokens,
                                      Forms& forms,
                                      Evaluator& evaluator,
                                      Declarations& declarations,
                                      lispb::FormId const form) -> ChildOccurrenceId {
    Fields const fields{sources, tokens, forms, form, LanguageKeyword::reserved, 1};
    fields.validate(sources, tokens, forms, is_schema_reserved_properties);
    auto& children{declarations.child_occurrences};
    auto const child{children.append()};
    children.kind[child] = lispb::LanguageKeyword::reserved;
    children.name[child] =
        forms.identifier(sources, tokens, fields.positional(forms, 0), "reserved region name");
    children.bits[child] =
        static_cast<std::uint32_t>(bounded_integer(sources,
                                                   tokens,
                                                   forms,
                                                   evaluator,
                                                   fields.required(sources, tokens, forms, P::bits),
                                                   "reserved width",
                                                   1,
                                                   64));
    return child;
}

auto SchemaAnalyzer::analyze_projections(Sources& sources,
                                         Tokens& tokens,
                                         Forms& forms,
                                         Evaluator& evaluator,
                                         Declarations& declarations,
                                         lispb::Fields const& owner,
                                         DeclarationHandle declaration)
    -> std::optional<CppProjection> {
    auto const kind{declaration.kind()};
    std::optional<CppProjection> result;
    bool seen{};
    for (auto const form : owner.declarations()) {
        if (!forms.is_list(tokens, form) ||
            forms.head_keyword(tokens, form) != LanguageKeyword::projections) {
            continue;
        }

        if (seen) {
            forms.fail(sources, tokens, form, "only one projections form is permitted");
        }
        seen = true;
        Fields const projections{sources, tokens, forms, form, LanguageKeyword::projections, 0};
        projections.validate(sources, tokens, forms, nullptr, is_schema_projections_declarations);
        for (auto const projection : projections.declarations()) {
            if (forms.head_keyword(tokens, projection) == LanguageKeyword::s7) {
                if (kind != LanguageKeyword::record && kind != LanguageKeyword::enum_array) {
                    forms.fail(sources,
                               tokens,
                               projection,
                               "S7 projection is not supported on this declaration");
                }
                auto& slot{kind == LanguageKeyword::record
                               ? declarations.records.s7_projection[declaration]
                               : declarations.enum_arrays.s7_projection[declaration]};
                if (slot) {
                    forms.fail(sources, tokens, projection, "only one S7 projection is permitted");
                }

                Fields const fields{sources, tokens, forms, projection, LanguageKeyword::s7, 0};
                fields.validate(sources,
                                tokens,
                                forms,
                                kind == LanguageKeyword::enum_array
                                    ? is_schema_s7_array_properties
                                    : is_schema_s7_projection_properties);
                auto& s7{slot.emplace()};
                s7.tag = forms.text_id(sources,
                                       tokens,
                                       fields.required(sources, tokens, forms, P::tag),
                                       "S7 record tag");
                if (kind == LanguageKeyword::enum_array) {
                    continue;
                }

                s7.positional =
                    boolean_or(sources, tokens, forms, evaluator, fields, P::positional);
                s7.constructor =
                    boolean_or(sources, tokens, forms, evaluator, fields, P::constructor, true);
                s7.reader_includes = declarations.range(
                    text_id_list_or(sources, tokens, forms, fields, P::reader_includes));
                continue;
            }

            if (result) {
                forms.fail(sources, tokens, projection, "only one C++ projection is permitted");
            }

            Fields const cpp{sources, tokens, forms, projection, LanguageKeyword::cpp, 0};
            cpp.validate(sources,
                         tokens,
                         forms,
                         kind == LanguageKeyword::enum_array ? nullptr
                                                             : is_schema_cpp_projection_properties);
            result.emplace();
            if (auto const storage{cpp.optional(tokens, forms, P::storage)}) {
                if (tokens.keyword(forms.token(*storage)) != LanguageKeyword::auto_) {
                    result->storage =
                        analyze_type_ref(sources, tokens, forms, declarations, *storage);
                }
            }
        }
    }

    return result;
}

auto SchemaAnalyzer::analyze_enumerator(Sources& sources,
                                        Tokens& tokens,
                                        Forms& forms,
                                        Evaluator& evaluator,
                                        Declarations& declarations,
                                        Fields const& value) -> EnumeratorId {
    value.validate(sources, tokens, forms, is_schema_enumerator_properties);
    auto& records{declarations.enumerators};
    auto const id{records.append()};
    records.name[id] =
        forms.identifier(sources, tokens, value.positional(forms, 0), "enumerator name");
    if (auto const operand{value.optional(tokens, forms, P::value)}) {
        records.initializer[id] = evaluator.integer(sources, tokens, forms, *operand, "enum value");
    }
    records.display_name[id] = optional_text_id(sources, tokens, forms, value, P::display_name);
    records.serialized_name[id] =
        optional_text_id(sources, tokens, forms, value, P::serialized_name);
    records.sentinel[id] = boolean_or(sources, tokens, forms, evaluator, value, P::sentinel);
    records.groups[id] =
        declarations.range(identifier_list_or(sources, tokens, forms, value, P::groups));
    return id;
}

auto SchemaAnalyzer::analyze_enum_array(Sources& sources,
                                        Tokens& tokens,
                                        Forms& forms,
                                        Evaluator& evaluator,
                                        Declarations& declarations,
                                        FormId const form) -> DeclarationHandle {
    Fields const fields{sources, tokens, forms, form, LanguageKeyword::enum_array, 1};
    fields.validate(
        sources, tokens, forms, is_schema_enum_array_properties, is_schema_enum_array_declarations);

    auto& arrays{declarations.enum_arrays};
    auto const id{arrays.append()};
    arrays.name[id] =
        forms.identifier(sources, tokens, fields.positional(forms, 0), "enum-array name");
    arrays.cpp_projection[id] =
        analyze_projections(sources, tokens, forms, evaluator, declarations, fields, id);
    arrays.index_type[id] = analyze_type_ref(
        sources, tokens, forms, declarations, fields.required(sources, tokens, forms, P::index));
    arrays.value_type[id] = analyze_type_ref(
        sources, tokens, forms, declarations, fields.required(sources, tokens, forms, P::value));
    return id;
}

auto SchemaAnalyzer::analyze_enum(Sources& sources,
                                  Tokens& tokens,
                                  Forms& forms,
                                  Evaluator& evaluator,
                                  Declarations& declarations,
                                  lispb::FormId const form,
                                  std::vector<EnumeratorId> values) -> DeclarationHandle {
    auto const has_underlying_type{
        forms.children(form).size() > 2 &&
        tokens.kind(forms.token(forms.children(form)[2])) != lispb::TokenKind::attribute &&
        (!forms.is_list(tokens, forms.children(form)[2]) ||
         forms.head_keyword(tokens, forms.children(form)[2]) == LanguageKeyword::type_ref)};
    Fields const fields{sources,
                        tokens,
                        forms,
                        form,
                        *forms.head_keyword(tokens, form),
                        has_underlying_type ? 2U : 1U};
    fields.validate(sources, tokens, forms, is_schema_enum_properties, is_schema_enum_declarations);
    for (auto const declaration : fields.declarations()) {
        if (forms.head_keyword(tokens, declaration) == LanguageKeyword::value) {
            Fields const value{sources, tokens, forms, declaration, LanguageKeyword::value, 1};
            values.push_back(
                analyze_enumerator(sources, tokens, forms, evaluator, declarations, value));
        }
    }

    std::vector<lispb::LanguageKeyword> helpers;
    if (auto const list{fields.optional(tokens, forms, P::helpers)}) {
        if (!forms.is_list(tokens, *list)) {
            forms.fail(sources, tokens, *list, "helpers must be a list");
        }

        if (!boolean_or(sources, tokens, forms, evaluator, fields, P::native_api)) {
            forms.fail(sources, tokens, *list, "helpers requires :native-api true");
        }

        for (auto const& child : forms.children(*list)) {
            helpers.push_back(
                forms.keyword(sources, tokens, child, "enum helper", is_schema_enum_helper));
        }
    }

    std::optional<std::uint8_t> bit_width;
    if (auto const value{fields.optional(tokens, forms, P::bit_width)}) {
        auto const parsed{
            unsigned_integer(sources, tokens, forms, evaluator, *value, "enum bit width")};
        if (parsed == 0 || parsed > 64) {
            forms.fail(sources, tokens, *value, "enum bit width must be between 1 and 64 bits");
        }

        bit_width = static_cast<std::uint8_t>(parsed);
    }

    auto& records{declarations.enums};
    auto const record_id{records.append()};
    auto const record_index{records.index(record_id)};
    records.name[record_index] =
        forms.identifier(sources, tokens, fields.positional(forms, 0), "enum name");
    records.description[record_index] =
        optional_text_id(sources, tokens, forms, fields, P::description);
    if (auto const description{fields.optional(tokens, forms, P::description)}) {
        auto const text{forms.text(sources, tokens, *description, "enum description")};
        if (text.find_first_of("\r\n") != std::string_view::npos || text.ends_with('\\')) {
            forms.fail(sources,
                       tokens,
                       fields.positional(forms, 0),
                       "enum description must fit on one comment line");
        }
    }

    records.underlying_type[record_index] =
        has_underlying_type
            ? std::optional{analyze_type_ref(
                  sources, tokens, forms, declarations, fields.positional(forms, 1))}
            : std::nullopt;
    records.values[record_index] = declarations.range(values);
    records.contiguous_groups[record_index] = declarations.range(
        identifier_list_or(sources, tokens, forms, fields, P::contiguous_groups));
    records.count[record_index] = optional_identifier(sources, tokens, forms, fields, P::count);
    records.cpp_projection[record_index] =
        analyze_projections(sources, tokens, forms, evaluator, declarations, fields, record_id);
    records.bit_width[record_index] = bit_width;
    records.signedness[record_index] = schema::EnumSignedness::unspecified;
    if (auto const signedness{fields.optional(tokens, forms, P::signed_)}) {
        records.signedness[record_index] =
            evaluator.boolean(sources, tokens, forms, *signedness, "signed")
                ? schema::EnumSignedness::signed_
                : schema::EnumSignedness::unsigned_;
    }

    records.enum_array[record_index] =
        boolean_or(sources, tokens, forms, evaluator, fields, P::enum_array);
    records.native_api[record_index] =
        boolean_or(sources, tokens, forms, evaluator, fields, P::native_api);
    records.helpers[record_index] = declarations.range(helpers);
    if (auto const ordering{fields.optional(tokens, forms, P::ordering)}) {
        if (forms.is_list(tokens, *ordering)) {
            records.ordering[record_index] = lispb::LanguageKeyword::priority;
            std::vector<StringId> groups;
            for (auto const group : forms.children(*ordering)) {
                groups.push_back(forms.identifier(sources, tokens, group, "ordering group"));
            }

            records.group_order[record_index] = declarations.range(groups);
        } else {
            auto const mode{forms.keyword(
                sources, tokens, *ordering, "enum ordering", is_schema_enum_ordering)};
            if (mode == lispb::LanguageKeyword::priority) {
                forms.fail(sources, tokens, *ordering, "group priority ordering requires a list");
            }

            records.ordering[record_index] = mode;
        }
    }

    order_enum_values(declarations, record_id);
    return record_id;
}

auto SchemaAnalyzer::analyze_facade_target_storage(Sources const& sources,
                                                   Tokens const& tokens,
                                                   Forms const& forms,
                                                   lispb::FormId const form) -> bool {
    auto const value{std::string{forms.text(sources, tokens, form, "facade target storage")}};
    if (tokens.keyword(forms.token(form)) == LanguageKeyword::pointer) {
        return false;
    }

    if (tokens.keyword(forms.token(form)) == LanguageKeyword::reference) {
        return true;
    }

    forms.fail(
        sources, tokens, form, std::format("expected 'pointer' or 'reference'; got '{}'", value));
}

auto SchemaAnalyzer::analyze_facade_access(Sources const& sources,
                                           Tokens const& tokens,
                                           Forms const& forms,
                                           lispb::Fields const& fields,
                                           lispb::LanguageKeyword const key,
                                           lispb::LanguageKeyword const fallback)
    -> lispb::LanguageKeyword {
    auto const form{fields.optional(tokens, forms, key)};
    return form ? forms.keyword(sources, tokens, *form, to_serialized_string(key), is_cpp_access)
                : fallback;
}

auto SchemaAnalyzer::analyze_facade_method(Sources& sources,
                                           Tokens& tokens,
                                           Forms& forms,
                                           Evaluator& evaluator,
                                           Declarations& declarations,
                                           lispb::FormId const form,
                                           std::optional<lispb::LanguageKeyword> const access)
    -> FacadeMethodId {
    Fields const method{sources, tokens, forms, form, LanguageKeyword::method, 2};
    method.validate(sources,
                    tokens,
                    forms,
                    is_schema_facade_method_properties,
                    is_schema_callable_declarations);
    std::vector<ParameterId> parameters;
    for (auto const parameter : method.declarations()) {
        parameters.push_back(
            analyze_parameter(sources, tokens, forms, evaluator, declarations, parameter));
    }

    auto& records{declarations.facade_methods};
    auto const id{records.append()};
    records.name[id] =
        forms.identifier(sources, tokens, method.positional(forms, 0), "facade method name");
    records.return_type[id] =
        analyze_type_ref(sources, tokens, forms, declarations, method.positional(forms, 1));
    records.parameters[id] = declarations.range(parameters);
    records.is_const[id] = boolean_or(sources, tokens, forms, evaluator, method, P::const_);
    records.is_noexcept[id] = boolean_or(sources, tokens, forms, evaluator, method, P::noexcept_);
    records.target_name[id] = optional_identifier(sources, tokens, forms, method, P::target_name);
    records.access[id] = access;
    return id;
}

auto SchemaAnalyzer::analyze_facade_friend_kind(Sources const& sources,
                                                Tokens const& tokens,
                                                Forms const& forms,
                                                lispb::Fields const& fields)
    -> lispb::LanguageKeyword {
    auto const form{fields.optional(tokens, forms, P::friend_kind)};
    if (!form) {
        return lispb::LanguageKeyword::class_;
    }

    return forms.keyword(sources, tokens, *form, "friend kind", is_cpp_record_kind);
}

auto SchemaAnalyzer::analyze_facade(Sources& sources,
                                    Tokens& tokens,
                                    Forms& forms,
                                    Evaluator& evaluator,
                                    Declarations& declarations,
                                    lispb::FormId const form) -> DeclarationHandle {
    Fields const fields{sources, tokens, forms, form, LanguageKeyword::facade, 3};
    fields.validate(
        sources, tokens, forms, is_schema_facade_properties, is_schema_facade_declarations);
    std::vector<FacadeMethodId> methods;
    for (auto const declaration : fields.declarations()) {
        auto const head{forms.head_keyword(tokens, declaration)};
        if (head == LanguageKeyword::method) {
            methods.push_back(analyze_facade_method(
                sources, tokens, forms, evaluator, declarations, declaration));
            continue;
        }

        auto const access{*head};
        Fields const group{sources, tokens, forms, declaration, *head, 0};
        group.validate(
            sources, tokens, forms, nullptr, is_schema_facade_access_section_declarations);
        for (auto const method : group.declarations()) {
            methods.push_back(analyze_facade_method(
                sources, tokens, forms, evaluator, declarations, method, access));
        }
    }

    auto reference_target{false};
    if (auto const value{fields.optional(tokens, forms, P::target_storage)}) {
        reference_target = analyze_facade_target_storage(sources, tokens, forms, *value);
    }

    auto& records{declarations.facades};
    auto const record_id{records.append()};
    auto const record_index{records.index(record_id)};
    records.name[record_index] =
        forms.identifier(sources, tokens, fields.positional(forms, 0), "facade name");
    records.target_type[record_index] =
        analyze_type_ref(sources, tokens, forms, declarations, fields.positional(forms, 1));
    records.target_member_name[record_index] =
        forms.identifier(sources, tokens, fields.positional(forms, 2), "facade target member name");
    records.methods[record_index] = declarations.range(methods);
    records.validation_lines[record_index] =
        declarations.range(cpp_lines_or(sources, tokens, forms, fields, P::validation));
    records.validation_dependencies[record_index] = declarations.range(
        identifier_list_or(sources, tokens, forms, fields, P::validation_dependencies));
    records.export_specifier[record_index] =
        analyze_export_specifier(sources, tokens, forms, fields);
    records.bind_access[record_index] = analyze_facade_access(
        sources, tokens, forms, fields, P::bind_access, lispb::LanguageKeyword::public_);
    records.method_access[record_index] = analyze_facade_access(
        sources, tokens, forms, fields, P::method_access, lispb::LanguageKeyword::public_);
    records.target_access[record_index] = analyze_facade_access(
        sources, tokens, forms, fields, P::target_access, lispb::LanguageKeyword::private_);
    records.friends[record_index] =
        declarations.range(text_id_list_or(sources, tokens, forms, fields, P::friends));
    records.friend_kind[record_index] = analyze_facade_friend_kind(sources, tokens, forms, fields);
    records.definitions_in_source[record_index] =
        boolean_or(sources, tokens, forms, evaluator, fields, P::definitions_in_source);
    records.reference_target[record_index] = reference_target;
    return record_id;
}

auto SchemaAnalyzer::analyze_control(Sources& sources,
                                     Tokens& tokens,
                                     Forms& forms,
                                     Evaluator& evaluator,
                                     Declarations& declarations,
                                     lispb::FormId const form) -> SettingControlId {
    Fields const fields{sources, tokens, forms, form, LanguageKeyword::control, 1};
    fields.validate(sources, tokens, forms, is_schema_control_properties);
    auto const kind{forms.keyword(sources,
                                  tokens,
                                  fields.positional(forms, 0),
                                  "setting control kind",
                                  is_schema_setting_control)};
    auto optional_number = [&](lispb::LanguageKeyword const key) -> std::optional<double> {
        auto const value{fields.optional(tokens, forms, key)};
        if (!value) {
            return std::nullopt;
        }
        auto const name{to_serialized_string(key)};
        if (kind == lispb::LanguageKeyword::integer_range) {
            return evaluator.bounded_integer(sources, tokens, forms, *value, name);
        }
        return evaluator.number(sources, tokens, forms, *value, name);
    };
    auto& records{declarations.setting_controls};
    auto const record_id{records.append()};
    auto const record_index{records.index(record_id)};
    records.kind[record_index] = kind;
    records.options_provider[record_index] =
        optional_text_id(sources, tokens, forms, fields, P::options_provider);
    records.availability_provider[record_index] =
        optional_text_id(sources, tokens, forms, fields, P::availability_provider);
    records.minimum[record_index] = optional_number(P::min);
    records.maximum[record_index] = optional_number(P::max);
    records.step[record_index] = optional_number(P::step);
    records.custom_row[record_index] =
        optional_text_id(sources, tokens, forms, fields, P::custom_row);
    return record_id;
}

auto SchemaAnalyzer::resolve_settings_storage(Sources const& sources,
                                              Tokens const& tokens,
                                              Forms const& forms,
                                              Declarations const& declarations,
                                              lispb::FormId form,
                                              StringId storage,
                                              std::optional<StringId> scope)
    -> ResolvedSettingsStorage {
    auto const& modules{declarations.normal_modules};
    auto const count{modules.settings.size()};
    for (std::size_t i{}; i < count; ++i) {
        auto const owner{modules.settings[i]};
        if (declarations.module_settings_store.namespace_name[owner] != scope) {
            continue;
        }

        for (auto id : declarations.items(modules.declarations[i])) {
            if (id.kind() == LanguageKeyword::record && declarations.records.name[id] == storage) {
                return {id, owner};
            }
        }
    }

    forms.fail(
        sources, tokens, form, "Declare the settings storage record before the settings module");
}

auto SchemaAnalyzer::analyze_setting(Sources& sources,
                                     Tokens& tokens,
                                     Forms& forms,
                                     Evaluator& evaluator,
                                     Declarations& declarations,
                                     lispb::FormId const form,
                                     DeclarationHandle storage,
                                     std::optional<StringId> scope) -> SettingId {
    Fields const fields{sources, tokens, forms, form, LanguageKeyword::setting, 2};
    fields.validate(
        sources, tokens, forms, is_schema_setting_properties, is_schema_setting_declarations);
    if (fields.declarations().size() != 1) {
        forms.fail(sources, tokens, form, "setting requires exactly one control declaration");
    }

    auto& records{declarations.settings};
    auto const record_id{records.append()};
    auto const record_index{records.index(record_id)};
    records.name[record_index] =
        forms.identifier(sources, tokens, fields.positional(forms, 0), "setting name");
    records.label[record_index] =
        forms.text_id(sources, tokens, fields.positional(forms, 1), "setting label");
    records.tooltip[record_index] = optional_text_id(sources, tokens, forms, fields, P::tooltip);
    records.category[record_index] = forms.identifier(
        sources, tokens, fields.required(sources, tokens, forms, P::category), "setting category");
    auto const groups{declarations.items(declarations.records.members[storage])};
    auto const& children{declarations.child_occurrences};
    auto const group{std::ranges::find(groups,
                                       records.category[record_index],
                                       [&](ChildOccurrenceId id) { return children.name[id]; })};
    if (group == groups.end()) {
        forms.fail(sources, tokens, form, "Setting category has no matching state record member");
    }

    auto const group_type{declarations.type_refs.unprefixed(children.type[*group])};
    auto const category_record{
        resolve_settings_storage(sources, tokens, forms, declarations, form, group_type, scope)
            .record};
    std::optional<ChildOccurrenceId> member;
    auto bind = [&](ChildOccurrenceId field, std::optional<StringId> packed_storage) {
        if (children.name[field] != records.name[record_index]) {
            return;
        }
        if (member) {
            forms.fail(sources, tokens, form, "Setting matches multiple state record members");
        }
        member = field;
        records.packed_storage[record_index] = packed_storage;
    };
    for (auto const field : declarations.items(declarations.records.members[category_record])) {
        if (children.member_visibility[field] == MemberVisibility::inline_members) {
            auto const type{declarations.type_refs.unprefixed(children.type[field])};
            auto const nested{
                resolve_settings_storage(sources, tokens, forms, declarations, form, type, scope)
                    .record};
            for (auto const logical : declarations.items(declarations.records.members[nested])) {
                bind(logical, children.name[field]);
            }
        } else {
            bind(field, std::nullopt);
        }
    }
    if (!member) {
        forms.fail(sources, tokens, form, "Setting has no matching state record member");
    }

    records.value_type[record_index] = children.type[*member];
    records.device[record_index] = fields.optional(tokens, forms, P::device).has_value()
                                     ? forms.keyword(sources,
                                                     tokens,
                                                     *fields.optional(tokens, forms, P::device),
                                                     "setting device",
                                                     is_schema_setting_device)
                                     : lispb::LanguageKeyword::shared;
    records.control[record_index] = analyze_control(
        sources, tokens, forms, evaluator, declarations, fields.declarations().front());
    return record_id;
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

auto SchemaAnalyzer::analyze_record_member(Sources& sources,
                                           Tokens& tokens,
                                           Forms& forms,
                                           Evaluator& evaluator,
                                           Declarations& declarations,
                                           lispb::FormId const form,
                                           bool packed,
                                           bool projected) -> ChildOccurrenceId {
    Fields const fields{sources, tokens, forms, form, LanguageKeyword::member, 2};
    fields.validate(
        sources, tokens, forms, is_schema_record_member_properties, is_schema_member_declarations);
    auto const count{fields.optional(tokens, forms, P::count)};
    std::optional<SemanticRelationId> relationship;
    std::optional<bool> exclude;
    for (auto const declaration : fields.declarations()) {
        if (forms.head_keyword(tokens, declaration) == P::s7) {
            if (!projected) {
                forms.fail(sources, tokens, declaration, "member s7 requires an S7 projection");
            }
            if (exclude) {
                forms.fail(sources, tokens, declaration, "only one member s7 form is permitted");
            }
            Fields const options{sources, tokens, forms, declaration, P::s7, 0};
            options.validate(sources, tokens, forms, is_schema_member_s7_properties);
            exclude = evaluator.boolean(sources,
                                        tokens,
                                        forms,
                                        options.required(sources, tokens, forms, P::exclude),
                                        "exclude");
            continue;
        }
        if (relationship) {
            forms.fail(sources, tokens, declaration, "member may have only one relationship");
        }
        relationship = analyze_relation(sources, tokens, forms, declarations, declaration);
    }

    auto& records{declarations.child_occurrences};
    auto const record_id{records.append()};
    auto const record_index{records.index(record_id)};
    records.name[record_index] =
        forms.identifier(sources, tokens, fields.positional(forms, 0), "record member name");
    records.type[record_index] =
        analyze_type_ref(sources, tokens, forms, declarations, fields.positional(forms, 1));
    records.count[record_index] =
        !count.has_value() ? std::nullopt
                           : std::optional<std::uint64_t>{unsigned_integer(
                                 sources, tokens, forms, evaluator, *count, "record member count")};
    records.relationship[record_index] = relationship;
    if (auto const key{fields.optional(tokens, forms, P::enum_accessor)}) {
        if (!forms.is_list(tokens, *key) || forms.children(*key).size() != 2) {
            forms.fail(sources, tokens, *key, "expected :enum-accessor (@Enum Enumerator)");
        }

        auto const parts{forms.children(*key)};
        if (forms.is_list(tokens, parts[0]) || !tokens.reference_name(forms.token(parts[0]))) {
            forms.fail(sources, tokens, parts[0], "expected a Lispb @enum reference");
        }
        records.enum_accessor[record_index] =
            EnumAccessorKey{analyze_type_ref(sources, tokens, forms, declarations, parts[0]),
                            forms.identifier(sources, tokens, parts[1], "accessor enumerator")};
    }
    if (auto const bits{fields.optional(tokens, forms, P::bits)}) {
        if (!is_auto_width(tokens, forms, *bits)) {
            records.bits[record_index] = static_cast<std::uint32_t>(
                bounded_integer(sources, tokens, forms, evaluator, *bits, "member bits", 1, 64));
        }
    }

    if (packed) {
        if (auto const value{fields.optional(tokens, forms, P::default_)}) {
            records.packed_default[record_id] =
                packed_integer(sources, tokens, forms, evaluator, *value, "member default");
        }
    } else if (auto const value{analyze_initializer(
                   sources, tokens, forms, evaluator, declarations, fields, P::member)}) {
        records.initializer[record_id] = *value;
    }

    if (boolean_or(sources, tokens, forms, evaluator, fields, P::inline_members)) {
        if (exclude) {
            forms.fail(sources, tokens, form, "member s7 requires a named field");
        }
        records.member_visibility[record_id] = MemberVisibility::inline_members;
    }

    auto& s7{records.s7[record_id]};
    s7.flags.set_exclude(exclude.value_or(false));
    s7.flags.set_nonzero(boolean_or(sources, tokens, forms, evaluator, fields, P::nonzero));
    s7.flags.set_positive(boolean_or(sources, tokens, forms, evaluator, fields, P::positive));
    s7.flags.set_nonnegative(boolean_or(sources, tokens, forms, evaluator, fields, P::nonnegative));
    s7.flags.set_finite(boolean_or(sources, tokens, forms, evaluator, fields, P::finite));
    s7.flags.set_nonempty(boolean_or(sources, tokens, forms, evaluator, fields, P::nonempty));
    auto bound = [&](lispb::LanguageKeyword key) -> S7Bound {
        auto const operand{fields.optional(tokens, forms, key)};
        if (!operand) {
            return {};
        }
        auto const id{evaluator.evaluate(sources, tokens, forms, *operand)};
        if (evaluator.is_float(id)) {
            return {.kind = BoundKind::float64, .float64 = evaluator.float_as_double(id)};
        }
        if (id.kind() != lispb::ValueKind::integer) {
            forms.fail(sources, tokens, *operand, "expected a numeric bound");
        }
        auto const integer{evaluator.integer(id)};
        if (integer.negative && !packed_integer_as_signed(integer)) {
            forms.fail(
                sources, tokens, *operand, "S7 integer bound is below the signed 64-bit range");
        }
        return {.kind = BoundKind::integer, .integer = integer};
    };
    s7.minimum = bound(P::minimum);
    s7.maximum = bound(P::maximum);
    if (s7.minimum.kind != BoundKind::absent && s7.maximum.kind != BoundKind::absent &&
        bound_exceeds(s7.minimum, s7.maximum)) {
        forms.fail(sources, tokens, form, "S7 field minimum exceeds maximum");
    }

    return record_id;
}

auto SchemaAnalyzer::analyze_record(Sources& sources,
                                    Tokens& tokens,
                                    Forms& forms,
                                    Evaluator& evaluator,
                                    Declarations& declarations,
                                    lispb::FormId const form) -> DeclarationHandle {
    Fields const fields{sources, tokens, forms, form, LanguageKeyword::record, 1};
    fields.validate(
        sources, tokens, forms, is_schema_record_properties, is_schema_record_declarations);
    auto comparison{lispb::LanguageKeyword::none};
    if (auto const value{fields.optional(tokens, forms, P::comparison)}) {
        comparison =
            forms.keyword(sources, tokens, *value, "record comparison", is_schema_comparison);
        if (comparison == lispb::LanguageKeyword::none) {
            forms.fail(sources, tokens, *value, "expected equality or three-way");
        }
    }

    std::vector<FunctionSchemaId> functions;
    std::vector<ChildOccurrenceId> members;
    std::vector<RecordGroup> groups;
    auto& records{declarations.records};
    auto const record_id{records.append()};
    auto const record_index{records.index(record_id)};
    records.name[record_index] =
        forms.identifier(sources, tokens, fields.positional(forms, 0), "record name");
    records.cpp_projection[record_index] =
        analyze_projections(sources, tokens, forms, evaluator, declarations, fields, record_id);
    if (auto const layout{fields.optional(tokens, forms, P::layout)}) {
        records.layout[record_index] =
            forms.keyword(sources, tokens, *layout, "layout", is_schema_layout);
    }
    auto const packed{records.layout[record_id] == P::packed};
    auto const projected{records.s7_projection[record_id].has_value()};

    members.reserve(fields.declarations().size());
    for (auto const declaration : fields.declarations()) {
        if (forms.head_keyword(tokens, declaration) == LanguageKeyword::function) {
            functions.push_back(
                analyze_function(sources, tokens, forms, evaluator, declarations, declaration));
        } else if (forms.head_keyword(tokens, declaration) == LanguageKeyword::reserved) {
            members.push_back(
                analyze_reserved(sources, tokens, forms, evaluator, declarations, declaration));
        } else if (forms.head_keyword(tokens, declaration) == LanguageKeyword::member) {
            members.push_back(analyze_record_member(
                sources, tokens, forms, evaluator, declarations, declaration, packed, projected));
        } else if (forms.head_keyword(tokens, declaration) == P::constructor) {
            if (!projected) {
                forms.fail(sources, tokens, declaration, "constructor requires an S7 projection");
            }
            auto& constructor{records.constructor[record_id]};
            if (constructor.mode != ConstructorMode::inferred) {
                forms.fail(sources, tokens, declaration, "duplicate record constructor");
            }
            auto const arguments{forms.children(declaration).subspan(1)};
            if (arguments.size() == 1 && forms.is_bare(tokens, arguments.front()) &&
                tokens.keyword(forms.token(arguments.front())) == P::all) {
                constructor.mode = ConstructorMode::all;
                continue;
            }
            std::vector<StringId> names;
            for (auto const argument : arguments) {
                auto const name{
                    forms.identifier(sources, tokens, argument, "constructor argument")};
                if (std::ranges::contains(names, name)) {
                    forms.fail(sources, tokens, argument, "duplicate constructor argument");
                }
                names.push_back(name);
            }
            constructor.mode = ConstructorMode::listed;
            constructor.arguments = declarations.range(names);
        } else if (forms.head_keyword(tokens, declaration) == LanguageKeyword::group) {
            auto const parts{forms.children(declaration)};
            if (parts.size() < 3) {
                forms.fail(sources, tokens, declaration, "expected (group Name member ...)");
            }

            std::vector<StringId> names;
            for (auto const member : parts.subspan(2)) {
                names.push_back(forms.identifier(sources, tokens, member, "record group member"));
            }
            groups.push_back({forms.identifier(sources, tokens, parts[1], "record group name"),
                              declarations.range(names)});
        }
    }

    records.members[record_index] = declarations.range(members);
    records.groups[record_index] = declarations.range(groups);

    if (auto const bits{fields.optional(tokens, forms, P::bits)}) {
        records.bits[record_index] = static_cast<std::uint32_t>(
            bounded_integer(sources, tokens, forms, evaluator, *bits, "record bits", 1, 64));
    }

    if (auto const invalid{fields.optional(tokens, forms, P::invalid_value)}) {
        records.invalid_value[record_index] =
            unsigned_integer(sources, tokens, forms, evaluator, *invalid, "invalid value");
    }

    if (auto const order{fields.optional(tokens, forms, P::bit_order)}) {
        records.bit_order[record_index] =
            forms.keyword(sources, tokens, *order, "bit order", is_schema_bit_order);
    }

    if (auto const order{fields.optional(tokens, forms, P::byte_order)}) {
        records.byte_order[record_index] =
            forms.keyword(sources, tokens, *order, "byte order", is_schema_byte_order);
    }

    records.export_specifier[record_index] =
        analyze_export_specifier(sources, tokens, forms, fields);
    records.comparison[record_index] = comparison;
    records.comparison_noexcept[record_index] =
        boolean_or(sources, tokens, forms, evaluator, fields, P::comparison_noexcept);
    records.constraint_policy[record_index] =
        optional_identifier(sources, tokens, forms, fields, P::constraint_policy);
    records.generate_member_names[record_index] =
        boolean_or(sources, tokens, forms, evaluator, fields, P::generate_member_names);
    records.functions[record_index] = declarations.range(functions);
    return record_id;
}

auto SchemaAnalyzer::analyze_tagged_union(Sources& sources,
                                          Tokens& tokens,
                                          Forms& forms,
                                          Evaluator& evaluator,
                                          Declarations& declarations,
                                          FormId const form) -> DeclarationHandle {
    Fields const fields{sources, tokens, forms, form, LanguageKeyword::tagged_union, 1};
    fields.validate(sources,
                    tokens,
                    forms,
                    is_schema_tagged_union_properties,
                    is_schema_tagged_union_declarations);
    if (auto const layout{fields.optional(tokens, forms, P::layout)};
        layout &&
        forms.keyword(sources, tokens, *layout, "tagged union layout", is_schema_layout) !=
            LanguageKeyword::packed) {
        forms.fail(sources, tokens, *layout, "tagged unions require packed layout");
    }

    auto& unions{declarations.tagged_unions};
    auto const id{unions.append()};
    unions.name[id] =
        forms.identifier(sources, tokens, fields.positional(forms, 0), "tagged union name");
    unions.cpp_projection[id] =
        analyze_projections(sources, tokens, forms, evaluator, declarations, fields, id);
    unions.export_specifier[id] = analyze_export_specifier(sources, tokens, forms, fields);
    if (auto const bits{fields.optional(tokens, forms, P::bits)}) {
        unions.bits[id] = static_cast<std::uint32_t>(
            bounded_integer(sources, tokens, forms, evaluator, *bits, "tagged union bits", 1, 64));
    }

    std::optional<FormId> tag_form;
    std::vector<ChildOccurrenceId> cases;
    std::vector<EnumeratorId> values;
    for (auto const declaration : fields.declarations()) {
        auto const head{forms.head_keyword(tokens, declaration)};
        if (head == LanguageKeyword::tag) {
            if (tag_form) {
                forms.fail(sources, tokens, declaration, "tagged union has more than one tag");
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
        Fields const alternative{
            sources, tokens, forms, declaration, LanguageKeyword::case_, has_payload ? 2U : 1U};
        auto const value{
            analyze_enumerator(sources, tokens, forms, evaluator, declarations, alternative)};
        values.push_back(value);
        auto& children{declarations.child_occurrences};
        auto const child{children.append()};
        children.name[child] = declarations.enumerators.name[value];
        if (has_payload) {
            children.type[child] = analyze_type_ref(
                sources, tokens, forms, declarations, alternative.positional(forms, 1));
        }
        cases.push_back(child);
    }

    if (cases.empty()) {
        forms.fail(sources, tokens, form, "tagged union requires at least one case");
    }
    unions.case_values[id] = declarations.range(values);
    auto& enums{declarations.enums};
    DeclarationHandle tag{};
    if (tag_form) {
        tag = analyze_enum(
            sources, tokens, forms, evaluator, declarations, *tag_form, std::move(values));
    } else {
        tag = enums.append();
        enums.name[tag] = declarations.strings().intern(
            std::format("{}Kind", declarations.strings().view(unions.name[id])));
        enums.values[tag] = declarations.range(values);
    }
    if (unions.cpp_projection[id] && !enums.cpp_projection[tag]) {
        enums.cpp_projection[tag] = CppProjection{};
    }
    auto const tag_type{declarations.type_refs.append()};
    declarations.type_refs.name[tag_type] = declarations.strings().intern(
        std::format("@{}", declarations.strings().view(enums.name[tag])));
    declarations.type_refs.logical_names.emplace(
        tag_type, ReferenceName{enums.name[tag], {}, enums.name[tag]});
    unions.tag_type[id] = tag_type;
    unions.tag_enum[id] = tag;
    unions.inferred_tag_name[id] = !tag_form;
    unions.cases[id] = declarations.range(cases);
    return id;
}

auto SchemaAnalyzer::analyze_integer_scalar(Sources& sources,
                                            Tokens& tokens,
                                            Forms& forms,
                                            Evaluator& evaluator,
                                            Declarations& declarations,
                                            lispb::FormId const form) -> DeclarationHandle {
    Fields const fields{sources, tokens, forms, form, LanguageKeyword::integer_scalar, 1};
    fields.validate(sources,
                    tokens,
                    forms,
                    is_schema_integer_scalar_properties,
                    is_schema_integer_scalar_declarations);

    std::optional<std::uint32_t> bit_width;
    if (auto const width{fields.optional(tokens, forms, P::bit_width)}) {
        if (!is_auto_width(tokens, forms, *width)) {
            auto const parsed{bounded_integer(
                sources, tokens, forms, evaluator, *width, "integer scalar bit width", 1, 64)};
            bit_width = static_cast<std::uint32_t>(parsed);
        }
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
                forms.fail(
                    sources, tokens, declaration, "integer scalar may have only one relationship");
            }
            relationship = analyze_relation(sources, tokens, forms, declarations, declaration);
            continue;
        }

        Fields const code{sources, tokens, forms, declaration, LanguageKeyword::code, 1};
        code.validate(sources, tokens, forms, is_schema_integer_code_properties);
        {
            auto& records{declarations.packed_named_codes};
            auto const record_id{records.append()};
            auto const record_index{records.index(record_id)};
            records.name[record_index] = forms.identifier(
                sources, tokens, code.positional(forms, 0), "integer scalar code name");
            records.value[record_index] =
                packed_integer(sources,
                               tokens,
                               forms,
                               evaluator,
                               code.required(sources, tokens, forms, P::value),
                               "integer scalar code value");
            records.sentinel[record_index] =
                boolean_or(sources, tokens, forms, evaluator, code, P::sentinel);
            named_codes.push_back(record_id);
        }
    }

    std::vector<lispb::LanguageKeyword> operators;
    if (auto const list{fields.optional(tokens, forms, P::operators)}) {
        if (!forms.is_list(tokens, *list)) {
            forms.fail(sources, tokens, *list, "operators must be a list");
        }
        for (auto const item : forms.children(*list)) {
            auto const op{forms.keyword(
                sources, tokens, item, "integer scalar operator", is_schema_scalar_operator)};
            if (std::ranges::contains(operators, op)) {
                forms.fail(sources, tokens, item, "duplicate integer scalar operator");
            }
            operators.push_back(op);
        }
    }

    auto& records{declarations.integer_scalars};
    auto const record_id{records.append()};
    auto const record_index{records.index(record_id)};
    records.name[record_index] =
        forms.identifier(sources, tokens, fields.positional(forms, 0), "integer scalar name");
    auto const signedness{boolean_or(sources, tokens, forms, evaluator, fields, P::signed_)};
    records.signedness[record_index] = signedness;
    auto const minimum_form{fields.optional(tokens, forms, P::minimum)};
    auto const maximum_form{fields.optional(tokens, forms, P::maximum)};
    if (!bit_width && (!minimum_form || !maximum_form)) {
        forms.fail(sources,
                   tokens,
                   form,
                   "integer scalar requires :bit-width or both :minimum and :maximum");
    }

    auto const width{bit_width.value_or(64)};
    auto const magnitude_bits{width - (signedness ? 1U : 0U)};
    auto const maximum{magnitude_bits == 64 ? std::numeric_limits<std::uint64_t>::max()
                                            : (std::uint64_t{1} << magnitude_bits) - 1};
    records.minimum_value[record_index] =
        minimum_form
            ? packed_integer(
                  sources, tokens, forms, evaluator, *minimum_form, "integer scalar minimum")
            : PackedIntegerValue::from_parts(signedness,
                                             signedness ? std::uint64_t{1} << magnitude_bits : 0);
    records.maximum_value[record_index] =
        maximum_form
            ? packed_integer(
                  sources, tokens, forms, evaluator, *maximum_form, "integer scalar maximum")
            : PackedIntegerValue{maximum};
    records.bit_width[record_index] = bit_width;
    records.named_codes[record_index] = declarations.range(named_codes);
    records.operators[record_index] = declarations.range(operators);
    records.relationship[record_index] = relationship;
    records.cpp_projection[record_index] =
        analyze_projections(sources, tokens, forms, evaluator, declarations, fields, record_id);
    return record_id;
}

auto SchemaAnalyzer::analyze_normal_declaration(Sources& sources,
                                                Tokens& tokens,
                                                Forms& forms,
                                                Evaluator& evaluator,
                                                Declarations& declarations,
                                                lispb::FormId const form) -> DeclarationHandle {
    auto const head{forms.head_keyword(tokens, form)};
    auto const kind{head};
    if (kind) {
        switch (*kind) {
            default:
                break;
            case LanguageKeyword::enum_:
                return analyze_enum(sources, tokens, forms, evaluator, declarations, form);
            case LanguageKeyword::enum_array:
                return analyze_enum_array(sources, tokens, forms, evaluator, declarations, form);
            case LanguageKeyword::integer_scalar:
                return analyze_integer_scalar(
                    sources, tokens, forms, evaluator, declarations, form);
            case LanguageKeyword::record:
                return analyze_record(sources, tokens, forms, evaluator, declarations, form);
            case LanguageKeyword::tagged_union:
                return analyze_tagged_union(sources, tokens, forms, evaluator, declarations, form);
            case LanguageKeyword::struct_:
                return analyze_soa(sources, tokens, forms, evaluator, declarations, form);
            case LanguageKeyword::facade:
                return analyze_facade(sources, tokens, forms, evaluator, declarations, form);
        }
    }

    forms.fail(sources,
               tokens,
               form,
               std::format("unknown normal module declaration '{}'",
                           forms.head(sources.strings(), tokens, form)));
}

auto SchemaAnalyzer::analyze_module(Sources& sources,
                                    Tokens& tokens,
                                    Forms& forms,
                                    Evaluator& evaluator,
                                    Declarations& declarations,
                                    lispb::FormId const form) -> ModuleHandle {
    auto const head{forms.head_keyword(tokens, form)};
    if (head == LanguageKeyword::schema_module) {
        Fields const fields{sources, tokens, forms, form, *head, 1};
        fields.validate(sources,
                        tokens,
                        forms,
                        is_schema_schema_module_properties,
                        is_schema_schema_module_declarations);
        auto& modules{declarations.normal_modules};
        auto const module{modules.append()};
        auto const module_index{modules.index(module)};
        modules.settings[module_index] =
            analyze_module_settings(sources, tokens, forms, declarations, fields);
        modules.s7_constructors[module_index] =
            boolean_or(sources, tokens, forms, evaluator, fields, P::s7_constructors);
        std::vector<DeclarationHandle> module_declarations;
        std::optional<DiagnosticId> first_error;
        for (auto const declaration_id : fields.declarations()) {
            try {
                auto const declaration{declaration_id};
                module_declarations.push_back(analyze_normal_declaration(
                    sources, tokens, forms, evaluator, declarations, declaration));
            } catch (lispb::SourceError const& error) {
                if (!first_error) {
                    first_error = error.diagnostic();
                }
            }
        }

        if (first_error) {
            throw lispb::SourceError{sources.diagnostics(), sources, *first_error};
        }

        modules.declarations[module_index] = declarations.range(module_declarations);
        return module;
    }

    if (head == LanguageKeyword::settings_module) {
        Fields const fields{sources, tokens, forms, form, *head, 1};
        fields.validate(sources,
                        tokens,
                        forms,
                        is_schema_settings_module_properties,
                        is_schema_settings_module_declarations);
        auto const storage_form{fields.required(sources, tokens, forms, P::storage)};
        auto const storage_id{
            forms.identifier(sources, tokens, storage_form, "settings storage record")};
        auto const* storage_ref{tokens.reference_name(forms.token(storage_form))};
        auto const storage{storage_ref ? storage_ref->spelling : storage_id};
        auto const [state, owner]{resolve_settings_storage(
            sources,
            tokens,
            forms,
            declarations,
            form,
            storage,
            optional_identifier(sources, tokens, forms, fields, P::namespace_))};
        std::vector<SettingCategoryId> categories;
        std::vector<SettingId> settings;
        std::optional<DiagnosticId> first_error;
        for (auto const declaration_id : fields.declarations()) {
            try {
                auto const declaration{declaration_id};
                if (forms.head_keyword(tokens, declaration) == LanguageKeyword::category) {
                    Fields const category{
                        sources, tokens, forms, declaration, LanguageKeyword::category, 2};
                    category.validate(sources, tokens, forms);
                    {
                        auto& records{declarations.setting_categories};
                        auto const record_id{records.append()};
                        auto const record_index{records.index(record_id)};
                        records.name[record_index] = forms.identifier(
                            sources, tokens, category.positional(forms, 0), "category name");
                        records.label[record_index] = forms.text_id(
                            sources, tokens, category.positional(forms, 1), "category label");
                        categories.push_back(record_id);
                    }
                } else {
                    settings.push_back(
                        analyze_setting(sources,
                                        tokens,
                                        forms,
                                        evaluator,
                                        declarations,
                                        declaration,
                                        state,
                                        declarations.module_settings_store.namespace_name[owner]));
                }
            } catch (lispb::SourceError const& error) {
                if (!first_error) {
                    first_error = error.diagnostic();
                }
            }
        }

        if (first_error) {
            throw lispb::SourceError{sources.diagnostics(), sources, *first_error};
        }

        auto& records{declarations.settings_modules};
        auto const record_id{records.append()};
        auto const record_index{records.index(record_id)};
        records.settings[record_index] =
            analyze_module_settings(sources, tokens, forms, declarations, fields);
        records.storage_module[record_index] = owner;
        records.state_name[record_index] = storage;
        records.export_specifier[record_index] =
            analyze_export_specifier(sources, tokens, forms, fields);
        records.categories[record_index] = declarations.range(categories);
        records.settings_list[record_index] = declarations.range(settings);
        return record_id;
    }

    forms.fail(sources,
               tokens,
               form,
               std::format("unknown module declaration '{}'",
                           forms.head(sources.strings(), tokens, form)));
}

auto SchemaAnalyzer::analyze_external_integer(Sources& sources,
                                              Tokens& tokens,
                                              Forms& forms,
                                              Evaluator& evaluator,
                                              RegisteredTypes& registered,
                                              lispb::FormId const form) -> ExternalScalarId {
    auto& decls{registered.declarations};
    Fields const fields{sources, tokens, forms, form, LanguageKeyword::integer, 0};
    fields.validate(sources,
                    tokens,
                    forms,
                    is_schema_external_integer_properties,
                    is_schema_external_integer_declarations);
    auto const width{
        evaluator.bounded_integer(sources,
                                  tokens,
                                  forms,
                                  fields.required(sources, tokens, forms, P::bit_width),
                                  "external integer bit width")};
    if (width < 1 || width > 64) {
        forms.fail(sources, tokens, form, "external integer bit width must be in the range 1..64");
    }

    auto const signedness{evaluator.boolean(sources,
                                            tokens,
                                            forms,
                                            fields.required(sources, tokens, forms, P::signed_),
                                            "external integer signedness")};
    auto const magnitude{std::uint64_t{1} << (width - 1)};
    auto const maximum{signedness    ? magnitude - 1
                       : width == 64 ? (std::numeric_limits<std::uint64_t>::max)()
                                     : (std::uint64_t{1} << width) - 1};
    auto minimum_value{signedness ? PackedIntegerValue::from_parts(true, magnitude)
                                  : PackedIntegerValue{0}};
    auto maximum_value{PackedIntegerValue{maximum}};
    if (auto const minimum{fields.optional(tokens, forms, P::minimum)}) {
        minimum_value =
            packed_integer(sources, tokens, forms, evaluator, *minimum, "external integer minimum");
    }

    if (auto const maximum_form{fields.optional(tokens, forms, P::maximum)}) {
        maximum_value = packed_integer(
            sources, tokens, forms, evaluator, *maximum_form, "external integer maximum");
    }

    std::vector<PackedNamedCodeId> named_codes;
    for (auto const declaration : fields.declarations()) {
        Fields const code{sources, tokens, forms, declaration, LanguageKeyword::code, 1};
        code.validate(sources, tokens, forms, is_schema_integer_code_properties);
        {
            auto& records{decls.packed_named_codes};
            auto const record_id{records.append()};
            auto const record_index{records.index(record_id)};
            records.name[record_index] =
                forms.identifier(sources, tokens, code.positional(forms, 0), "code name");
            records.value[record_index] =
                packed_integer(sources,
                               tokens,
                               forms,
                               evaluator,
                               code.required(sources, tokens, forms, P::value),
                               "code value");
            records.sentinel[record_index] =
                boolean_or(sources, tokens, forms, evaluator, code, P::sentinel);
            named_codes.push_back(record_id);
        }
    }

    return registered.add_integer(signedness,
                                  minimum_value,
                                  maximum_value,
                                  static_cast<std::uint8_t>(width),
                                  decls.range(named_codes));
}

auto SchemaAnalyzer::analyze_type_definition(Sources& sources,
                                             Tokens& tokens,
                                             Forms& forms,
                                             Evaluator& evaluator,
                                             lispb::FormId const form,
                                             TypeRegistry& registry) -> TypeBinding {
    Fields const fields{sources, tokens, forms, form, LanguageKeyword::type, 1};
    fields.validate(sources,
                    tokens,
                    forms,
                    is_schema_type_definition_properties,
                    is_schema_type_definition_declarations);
    ExternalScalarId semantics;
    SchemaInitializer s7_default;
    auto& cpp_types{registry.cpp_types};
    auto const spelling{std::string{forms.text(
        sources, tokens, fields.required(sources, tokens, forms, P::spelling), "type spelling")}};
    std::vector<cpp::TypeDependencyId> dependencies;
    if (auto const header{optional_text(sources, tokens, forms, fields, P::header)}) {
        dependencies.push_back(cpp_types.dependency(spelling, *header));
    }

    auto const type{cpp_types.add(spelling, dependencies)};
    if (auto const pass_by{fields.optional(tokens, forms, P::pass_by)}) {
        cpp_types.set_parameter_passing(
            type,
            forms.keyword(
                sources, tokens, *pass_by, "parameter passing", is_cpp_parameter_passing));
    }

    for (auto const declaration : fields.declarations()) {
        if (forms.head_keyword(tokens, declaration) == P::s7) {
            if (s7_default.kind != InitializerKind::absent) {
                forms.fail(sources, tokens, declaration, "only one type s7 form is permitted");
            }
            Fields const options{sources, tokens, forms, declaration, P::s7, 0};
            options.validate(sources, tokens, forms, is_schema_type_s7_properties);
            auto const value{analyze_initializer(
                sources, tokens, forms, evaluator, registry.declarations, options, P::s7)};
            if (!value) {
                forms.fail(sources, tokens, declaration, "type s7 requires :default");
            }
            s7_default = *value;
            continue;
        }
        if (semantics.kind() != ExternalScalarKind::none) {
            forms.fail(sources, tokens, declaration, "type may have only one scalar description");
        }

        if (forms.head_keyword(tokens, declaration) == LanguageKeyword::integer) {
            semantics = analyze_external_integer(
                sources, tokens, forms, evaluator, registry.registered, declaration);
        } else {
            Fields const float_fields{
                sources, tokens, forms, declaration, LanguageKeyword::floating_point, 0};
            float_fields.validate(sources, tokens, forms, is_schema_external_float_properties);
            semantics = registry.registered.add_float_format(
                forms.keyword(sources,
                              tokens,
                              float_fields.required(sources, tokens, forms, P::format),
                              "floating-point format",
                              is_schema_float_format));
        }
    }

    auto const id{registry.registered.append(type, semantics)};
    registry.registered.s7_defaults[registry.registered.index(id)] = s7_default;
    return {forms.identifier(sources, tokens, fields.positional(forms, 0), "type name"), id};
}

}
