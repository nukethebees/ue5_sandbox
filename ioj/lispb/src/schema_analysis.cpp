#include "schema_analysis.h"

#include "enum_ordering.h"

#include <lispb/cpp/cpp_types.h>
#include <lispb/cpp/indices.h>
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
#include <lispb/syntax/fields.h>
#include <lispb/syntax/indices.h>
#include <lispb/syntax/source_error.h>
#include <lispb/syntax/sources.h>
#include <lispb/syntax/syntax.h>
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
auto is_auto_width(lispb::Syntax const& syntax, FormId const form) -> bool {
    return syntax.is_bare(form) && syntax.keyword(form) == LanguageKeyword::auto_;
}

auto bounded_integer(lispb::Syntax& syntax,
                     FormId const form,
                     std::string_view const purpose,
                     int const minimum,
                     int const maximum) -> int {
    auto const value{syntax.evaluator().bounded_integer(form, purpose)};
    if (value < minimum || value > maximum) {
        syntax.fail(
            syntax.span(form),
            std::format(
                "{} must be in the range {}..{}, got {}", purpose, minimum, maximum, value));
    }

    return value;
}
}

SchemaAnalyzer::SchemaAnalyzer(lispb::Syntax& syntax)
    : syntax_{syntax} {}

auto SchemaAnalyzer::optional_text_id(lispb::Fields const& fields, lispb::LanguageKeyword const key)
    -> std::optional<lispb::StringId> {
    auto const name{to_serialized_string(key)};
    auto const value{fields.optional(key)};
    return value ? std::optional{syntax_.text_id(*value, name)} : std::nullopt;
}

auto SchemaAnalyzer::analyze_export_specifier(lispb::Fields const& fields) -> lispb::StringId {
    auto const value{fields.optional(P::export_specifier)};
    if (!value) {
        return {};
    }

    auto const result{syntax_.identifier(*value, "export specifier")};
    if (result.value == 0) {
        syntax_.fail(*value, "export specifier cannot be empty");
    }

    return result;
}

auto SchemaAnalyzer::optional_identifier(lispb::Fields const& fields,
                                         lispb::LanguageKeyword const key)
    -> std::optional<lispb::StringId> {
    auto const name{to_serialized_string(key)};
    auto const value{fields.optional(key)};
    return value ? std::optional{syntax_.identifier(*value, name)} : std::nullopt;
}

auto SchemaAnalyzer::text_id_list(lispb::FormId const form, std::string_view const purpose)
    -> std::vector<lispb::StringId> {
    if (!syntax_.is_list(form)) {
        syntax_.fail(form, std::format("{} must be a list", purpose));
    }

    std::vector<lispb::StringId> result;
    result.reserve(syntax_.children(form).size());
    for (auto const child : syntax_.children(form)) {
        result.push_back(syntax_.text_id(child, purpose));
    }

    return result;
}

auto SchemaAnalyzer::identifier_list(lispb::FormId const form, std::string_view const purpose)
    -> std::vector<lispb::StringId> {
    if (!syntax_.is_list(form)) {
        syntax_.fail(form, std::format("{} must be a list", purpose));
    }

    std::vector<lispb::StringId> result;
    result.reserve(syntax_.children(form).size());
    for (auto const child : syntax_.children(form)) {
        result.push_back(syntax_.identifier(child, purpose));
    }

    return result;
}

auto SchemaAnalyzer::text_id_list_or(lispb::Fields const& fields, lispb::LanguageKeyword const key)
    -> std::vector<lispb::StringId> {
    auto const name{to_serialized_string(key)};
    auto const value{fields.optional(key)};
    return value ? text_id_list(*value, name) : std::vector<lispb::StringId>{};
}

auto SchemaAnalyzer::identifier_list_or(lispb::Fields const& fields,
                                        lispb::LanguageKeyword const key)
    -> std::vector<lispb::StringId> {
    auto const name{to_serialized_string(key)};
    auto const value{fields.optional(key)};
    return value ? identifier_list(*value, name) : std::vector<lispb::StringId>{};
}

auto SchemaAnalyzer::unsigned_integer(lispb::FormId const form, std::string_view const purpose)
    -> std::uint64_t {
    auto const value{evaluator_.integer(form, purpose)};
    if (value.negative) {
        syntax_.fail(
            syntax_.span(form),
            std::format("{} requires a nonnegative integer, got -{}", purpose, value.magnitude));
    }
    return value.magnitude;
}

auto SchemaAnalyzer::packed_integer(lispb::FormId const form, std::string_view const purpose)
    -> PackedIntegerValue {
    return evaluator_.integer(form, purpose);
}

auto SchemaAnalyzer::optional_text(lispb::Fields const& fields, lispb::LanguageKeyword const key)
    -> std::optional<std::string> {
    auto const name{to_serialized_string(key)};
    auto const value{fields.optional(key)};
    return !value.has_value() ? std::nullopt
                              : std::optional<std::string>{std::string{syntax_.text(*value, name)}};
}

auto SchemaAnalyzer::cpp_lines_or(lispb::Fields const& fields, lispb::LanguageKeyword const key)
    -> std::vector<lispb::StringId> {
    auto const name{to_serialized_string(key)};
    auto const value{fields.optional(key)};
    if (!value.has_value()) {
        return {};
    }

    if (syntax_.kind(*value) != lispb::TokenKind::raw_literal) {
        return text_id_list(*value, name);
    }

    if (syntax_.keyword(*value) != LanguageKeyword::cpp) {
        syntax_.fail(
            *value,
            std::format("{} requires a #cpp raw literal; got #{}", name, syntax_.tag(*value)));
    }

    if (syntax_.text(*value).empty()) {
        return {};
    }

    return {syntax_.text_id(*value)};
}

auto SchemaAnalyzer::boolean_or(lispb::Fields const& fields,
                                lispb::LanguageKeyword const key,
                                bool const fallback) -> bool {
    auto const name{to_serialized_string(key)};
    auto const value{fields.optional(key)};
    return value ? syntax_.evaluator().boolean(*value, name) : fallback;
}

auto SchemaAnalyzer::analyze_type_ref(Declarations& declarations, lispb::FormId const form)
    -> TypeRefId {
    auto& records{declarations.type_refs};
    auto const record_id{records.append()};
    auto name_form{form};
    if (syntax_.is_list(form)) {
        Fields const fields{syntax_, form, LanguageKeyword::type_ref, 1};
        fields.validate(is_schema_type_ref_properties);
        name_form = fields.positional(0);
        records.suffix[record_id] = optional_text_id(fields, P::suffix).value_or(StringId{});
        records.nested[record_id] = optional_text_id(fields, P::nested);
    }
    records.name[record_id] = syntax_.identifier(name_form, "type reference");
    if (auto const* reference{syntax_.reference_name(name_form)}) {
        records.logical_names.emplace(record_id, *reference);
    }
    return record_id;
}

auto SchemaAnalyzer::analyze_initializer(Declarations& declarations,
                                         lispb::Fields const& fields,
                                         lispb::LanguageKeyword key)
    -> std::optional<SchemaInitializer> {
    auto const form{fields.optional(key)};
    if (!form) {
        return {};
    }
    auto& values{declarations.initializers};
    auto const add = [&](InitializerKind kind, auto& column, auto value) {
        auto const index{static_cast<std::uint32_t>(column.size())};
        column.push_back(value);
        return SchemaInitializer{kind, index, syntax_.span(*form)};
    };
    if (syntax_.kind(*form) == lispb::TokenKind::raw_literal) {
        auto const tag{key == P::s7_default ? LanguageKeyword::s7 : LanguageKeyword::cpp};
        if (syntax_.keyword(*form) != tag) {
            syntax_.fail(*form,
                         std::format("expected a #{} initializer", to_serialized_string(tag)));
        }
        return add(InitializerKind::target, values.texts, syntax_.text_id(*form));
    }
    auto const id{evaluator_.evaluate(*form)};
    switch (id.kind()) {
        case lispb::ValueKind::integer:
            return add(InitializerKind::integer, values.integers, evaluator_.integer(id));
        case lispb::ValueKind::float32:
            return add(InitializerKind::float32, values.float32_values, evaluator_.float32(id));
        case lispb::ValueKind::float64:
            return add(InitializerKind::float64, values.float64_values, evaluator_.float64(id));
        case lispb::ValueKind::string:
            return add(InitializerKind::string, values.texts, evaluator_.string(id));
        case lispb::ValueKind::boolean:
            return SchemaInitializer{InitializerKind::boolean,
                                     static_cast<std::uint32_t>(evaluator_.boolean(id)),
                                     syntax_.span(*form)};
        case lispb::ValueKind::syntax:
            syntax_.fail(*form, "expected a scalar initializer or #cpp expression");
    }
    std::unreachable();
}
auto SchemaAnalyzer::analyze_parameter(Declarations& declarations, lispb::FormId const form)
    -> ParameterId {
    Fields const fields{syntax_, form, LanguageKeyword::parameter, 2};
    fields.validate(is_schema_parameter_properties);
    auto& records{declarations.parameters};
    auto const record_id{records.append()};
    auto const record_index{records.index(record_id)};
    records.type[record_index] = analyze_type_ref(declarations, fields.positional(1));
    records.name[record_index] = syntax_.identifier(fields.positional(0), "parameter name");
    records.default_value[record_index] = analyze_initializer(declarations, fields, P::default_);
    records.is_pack[record_index] = boolean_or(fields, P::pack);
    return record_id;
}

auto SchemaAnalyzer::analyze_function(Declarations& declarations,
                                      lispb::FormId const form,
                                      bool soa_owner) -> FunctionSchemaId {
    Fields const fields{syntax_, form, *syntax_.head_keyword(form), 2};
    fields.validate(is_schema_function_properties, is_schema_function_declarations);
    std::vector<ParameterId> parameters;
    for (auto const declaration : fields.declarations()) {
        parameters.push_back(analyze_parameter(declarations, declaration));
    }

    std::optional<TypeRefId> trailing_return_type;
    if (auto const value{fields.optional(P::trailing_return_type)}) {
        trailing_return_type = analyze_type_ref(declarations, *value);
    }

    auto const is_static{boolean_or(fields, P::static_)};
    auto const is_const{
        boolean_or(fields,
                   P::const_,
                   syntax_.head_keyword(form) == LanguageKeyword::view_function && !is_static)};
    if (syntax_.head_keyword(form) == LanguageKeyword::view_function && !is_static && !is_const) {
        syntax_.fail(
            form, "view-function must be const; use mutable-view-function for a mutable receiver");
    }

    auto body_lines{cpp_lines_or(fields, P::body)};
    if (fields.optional(P::body).has_value() && body_lines.empty()) {
        body_lines.emplace_back();
    }

    if (fields.optional(P::append_columns) && !soa_owner) {
        syntax_.fail(form, "append-columns requires an owning SOA function");
    }

    auto& records{declarations.functions};
    auto const record_id{records.append()};
    auto const record_index{records.index(record_id)};
    records.name[record_index] = syntax_.identifier(fields.positional(0), "function name");
    records.return_type[record_index] = analyze_type_ref(declarations, fields.positional(1));
    records.parameters[record_index] = declarations.range(parameters);
    records.body_lines[record_index] = declarations.range(body_lines);
    if (fields.optional(P::append_columns)) {
        records.append_columns[record_index] =
            declarations.range(identifier_list_or(fields, P::append_columns));
    }

    records.dependencies[record_index] =
        declarations.range(identifier_list_or(fields, P::dependencies));
    records.trailing_return_type[record_index] = trailing_return_type;
    records.is_const[record_index] = is_const;
    records.is_noexcept[record_index] = boolean_or(fields, P::noexcept_);
    records.is_static[record_index] = is_static;
    records.is_inline[record_index] = boolean_or(fields, P::inline_);
    records.definition_in_source[record_index] = boolean_or(fields, P::definition_in_source);
    records.template_parameters[record_index] = optional_text_id(fields, P::template_parameters);
    records.requires_clause[record_index] = optional_text_id(fields, P::requires_);
    records.is_constexpr[record_index] = boolean_or(fields, P::constexpr_);
    records.is_nodiscard[record_index] = boolean_or(fields, P::nodiscard);
    return record_id;
}

auto SchemaAnalyzer::analyze_member(Declarations& declarations, lispb::FormId const form)
    -> SoaMemberId {
    Fields const fields{syntax_, form, LanguageKeyword::member, 3};
    fields.validate(is_schema_soa_member_properties, is_schema_soa_member_declarations);
    auto const kind_name{syntax_.text(fields.positional(1), "member kind")};
    auto const parsed_kind{syntax_.keyword(fields.positional(1))};
    if (!parsed_kind || !is_schema_soa_member_kind(*parsed_kind)) {
        syntax_.fail(fields.positional(1), std::format("unknown SOA member kind '{}'", kind_name));
    }

    auto const kind{*parsed_kind};
    std::vector<SoaMaskDimensionId> mask_dimensions;
    if (auto const dimensions{fields.optional(P::mask_dimensions)}) {
        if (!syntax_.is_list(*dimensions)) {
            syntax_.fail(*dimensions, "mask-dimensions must be a list");
        }

        for (auto const& dimension : syntax_.children(*dimensions)) {
            if (!syntax_.is_list(dimension) || syntax_.children(dimension).size() != 2) {
                syntax_.fail(dimension,
                             "mask dimension must contain an index name and extent expression");
            }
            {
                auto& records{declarations.soa_mask_dimensions};
                auto const record_id{records.append()};
                auto const record_index{records.index(record_id)};
                records.index_name[record_index] =
                    syntax_.identifier(syntax_.children(dimension)[0], "mask dimension index name");
                records.extent[record_index] =
                    syntax_.text_id(syntax_.children(dimension)[1], "mask dimension extent");
                mask_dimensions.push_back(record_id);
            }
        }
    }

    std::optional<SemanticRelationId> relationship;
    for (auto const declaration : fields.declarations()) {
        if (relationship.has_value()) {
            syntax_.fail(declaration, "SOA member may have only one relationship");
        }
        relationship = analyze_relation(declarations, declaration);
    }

    auto& records{declarations.soa_members};
    auto const record_id{records.append()};
    auto const record_index{records.index(record_id)};
    records.name[record_index] = syntax_.identifier(fields.positional(0), "member name");
    records.kind[record_index] = kind;
    records.type[record_index] = analyze_type_ref(declarations, fields.positional(2));
    records.equivalent_member[record_index] = optional_identifier(fields, P::equivalent_member);
    records.equivalent_accessor[record_index] = boolean_or(fields, P::equivalent_accessor);
    records.mask_field[record_index] = boolean_or(fields, P::mask_field);
    records.mask_dimensions[record_index] = declarations.range(mask_dimensions);
    records.relationship[record_index] = relationship;
    return record_id;
}

auto SchemaAnalyzer::analyze_soa(Declarations& declarations, lispb::FormId const form)
    -> DeclarationHandle {
    Fields const fields{syntax_, form, LanguageKeyword::struct_, 1};
    fields.validate(is_schema_soa_properties, is_schema_soa_declarations);

    std::vector<SoaMemberId> members;
    std::vector<FunctionSchemaId> functions;
    std::vector<FunctionSchemaId> const_view_functions;
    std::vector<FunctionSchemaId> mutable_view_functions;
    for (auto const declaration : fields.declarations()) {
        auto const head{syntax_.head_keyword(declaration)};
        if (head == LanguageKeyword::member) {
            members.push_back(analyze_member(declarations, declaration));
        } else if (head == LanguageKeyword::function) {
            functions.push_back(analyze_function(declarations, declaration, true));
        } else if (head == LanguageKeyword::view_function) {
            const_view_functions.push_back(analyze_function(declarations, declaration));
        } else if (head == LanguageKeyword::mutable_view_function) {
            mutable_view_functions.push_back(analyze_function(declarations, declaration));
        }
    }

    std::optional<TypeRefId> equivalent_type;
    if (auto const value{fields.optional(P::equivalent_type)}) {
        equivalent_type = analyze_type_ref(declarations, *value);
    }

    auto& records{declarations.soas};
    auto const record_id{records.append()};
    auto const record_index{records.index(record_id)};
    records.name[record_index] = syntax_.identifier(fields.positional(0), "struct name");
    records.members[record_index] = declarations.range(members);
    records.export_specifier[record_index] = analyze_export_specifier(fields);
    records.functions[record_index] = declarations.range(functions);
    records.mutable_view_functions[record_index] = declarations.range(mutable_view_functions);
    records.using_declarations[record_index] =
        declarations.range(text_id_list_or(fields, P::using_declarations));
    records.equivalent_type[record_index] = equivalent_type;
    records.equivalent_constructor[record_index] =
        optional_text_id(fields, P::equivalent_constructor);
    records.layout_only[record_index] = boolean_or(fields, P::layout_only);
    records.field_mask_name[record_index] = optional_identifier(fields, P::field_mask_name);
    records.field_enum_name[record_index] = optional_identifier(fields, P::field_enum_name);
    records.const_view_functions[record_index] = declarations.range(const_view_functions);
    return record_id;
}

auto SchemaAnalyzer::analyze_module_settings(Declarations& declarations,
                                             lispb::Fields const& fields) -> ModuleSettingsId {
    auto const source{optional_text_id(fields, P::source)};
    auto& records{declarations.module_settings_store};
    auto const record_id{records.append()};
    auto const record_index{records.index(record_id)};
    records.name[record_index] = syntax_.identifier(fields.positional(0), "module name");
    records.header[record_index] = optional_text_id(fields, P::header).value_or(StringId{});
    records.source[record_index] = source;
    records.header_include[record_index] = optional_text_id(fields, P::header_include);
    records.namespace_name[record_index] = optional_identifier(fields, P::namespace_);
    records.prelude_lines[record_index] = declarations.range(cpp_lines_or(fields, P::prelude));
    records.epilogue_lines[record_index] = declarations.range(cpp_lines_or(fields, P::epilogue));
    return record_id;
}

auto SchemaAnalyzer::analyze_relation(Declarations& declarations, lispb::FormId const form)
    -> SemanticRelationId {
    Fields const relation{syntax_, form, LanguageKeyword::relation, 2};
    relation.validate(is_schema_relation_properties);
    auto const unit{relation.optional(P::unit)};
    auto& records{declarations.semantic_relations};
    auto const record_id{records.append()};
    auto const record_index{records.index(record_id)};
    records.kind[record_index] =
        syntax_.keyword(relation.positional(0), "semantic relationship kind", is_schema_relation);
    records.target[record_index] = analyze_type_ref(declarations, relation.positional(1));
    records.unit[record_index] = !unit.has_value()
                                   ? std::nullopt
                                   : std::optional{syntax_.keyword(
                                         *unit, "semantic relation unit", is_schema_relation_unit)};
    return record_id;
}

auto SchemaAnalyzer::analyze_reserved(Declarations& declarations, lispb::FormId const form)
    -> ChildOccurrenceId {
    Fields const fields{syntax_, form, LanguageKeyword::reserved, 1};
    fields.validate(is_schema_reserved_properties);
    auto& children{declarations.child_occurrences};
    auto const child{children.append()};
    children.kind[child] = lispb::LanguageKeyword::reserved;
    children.name[child] = syntax_.identifier(fields.positional(0), "reserved region name");
    children.bits[child] = static_cast<std::uint32_t>(
        bounded_integer(syntax_, fields.required(P::bits), "reserved width", 1, 64));
    return child;
}

auto SchemaAnalyzer::analyze_projections(Declarations& declarations, lispb::Fields const& owner)
    -> std::optional<CppProjection> {
    std::optional<CppProjection> result;
    bool seen{};
    for (auto const form : owner.declarations()) {
        if (!syntax_.is_list(form) || syntax_.head_keyword(form) != LanguageKeyword::projections) {
            continue;
        }

        if (seen) {
            syntax_.fail(form, "only one projections form is permitted");
        }
        seen = true;
        Fields const projections{syntax_, form, LanguageKeyword::projections, 0};
        projections.validate(nullptr, is_schema_projections_declarations);
        for (auto const projection : projections.declarations()) {
            if (result) {
                syntax_.fail(projection, "only one C++ projection is permitted");
            }

            Fields const cpp{syntax_, projection, LanguageKeyword::cpp, 0};
            cpp.validate(is_schema_cpp_projection_properties);
            result.emplace();
            if (auto const storage{cpp.optional(P::storage)}) {
                if (syntax_.keyword(*storage) != LanguageKeyword::auto_) {
                    result->storage = analyze_type_ref(declarations, *storage);
                }
            }
        }
    }

    return result;
}

auto SchemaAnalyzer::analyze_enumerator(Declarations& declarations, Fields const& value)
    -> EnumeratorId {
    value.validate(is_schema_enumerator_properties);
    auto& records{declarations.enumerators};
    auto const id{records.append()};
    records.name[id] = syntax_.identifier(value.positional(0), "enumerator name");
    if (auto const operand{value.optional(P::value)}) {
        records.initializer[id] = evaluator_.integer(*operand, "enum value");
    }
    records.display_name[id] = optional_text_id(value, P::display_name);
    records.serialized_name[id] = optional_text_id(value, P::serialized_name);
    records.sentinel[id] = boolean_or(value, P::sentinel);
    records.groups[id] = declarations.range(identifier_list_or(value, P::groups));
    return id;
}

auto SchemaAnalyzer::analyze_enum(Declarations& declarations,
                                  lispb::FormId const form,
                                  std::vector<EnumeratorId> values) -> DeclarationHandle {
    auto const has_underlying_type{
        syntax_.children(form).size() > 2 &&
        syntax_.kind(syntax_.children(form)[2]) != lispb::TokenKind::attribute &&
        (!syntax_.is_list(syntax_.children(form)[2]) ||
         syntax_.head_keyword(syntax_.children(form)[2]) == LanguageKeyword::type_ref)};
    Fields const fields{syntax_, form, *syntax_.head_keyword(form), has_underlying_type ? 2U : 1U};
    fields.validate(is_schema_enum_properties, is_schema_enum_declarations);
    auto const cpp_projection{analyze_projections(declarations, fields)};
    for (auto const declaration : fields.declarations()) {
        if (syntax_.head_keyword(declaration) == LanguageKeyword::value) {
            Fields const value{syntax_, declaration, LanguageKeyword::value, 1};
            values.push_back(analyze_enumerator(declarations, value));
        }
    }

    std::vector<lispb::LanguageKeyword> helpers;
    if (auto const list{fields.optional(P::helpers)}) {
        if (!syntax_.is_list(*list)) {
            syntax_.fail(*list, "helpers must be a list");
        }

        if (!boolean_or(fields, P::native_api)) {
            syntax_.fail(*list, "helpers requires :native-api true");
        }

        for (auto const& child : syntax_.children(*list)) {
            helpers.push_back(syntax_.keyword(child, "enum helper", is_schema_enum_helper));
        }
    }

    std::optional<std::uint8_t> bit_width;
    if (auto const value{fields.optional(P::bit_width)}) {
        auto const parsed{unsigned_integer(*value, "enum bit width")};
        if (parsed == 0 || parsed > 64) {
            syntax_.fail(*value, "enum bit width must be between 1 and 64 bits");
        }

        bit_width = static_cast<std::uint8_t>(parsed);
    }

    auto& records{declarations.enums};
    auto const record_id{records.append()};
    auto const record_index{records.index(record_id)};
    records.name[record_index] = syntax_.identifier(fields.positional(0), "enum name");
    records.description[record_index] = optional_text_id(fields, P::description);
    if (auto const description{fields.optional(P::description)}) {
        auto const text{syntax_.text(*description, "enum description")};
        if (text.find_first_of("\r\n") != std::string_view::npos || text.ends_with('\\')) {
            syntax_.fail(fields.positional(0), "enum description must fit on one comment line");
        }
    }

    records.underlying_type[record_index] =
        has_underlying_type ? std::optional{analyze_type_ref(declarations, fields.positional(1))}
                            : std::nullopt;
    records.values[record_index] = declarations.range(values);
    records.contiguous_groups[record_index] =
        declarations.range(identifier_list_or(fields, P::contiguous_groups));
    records.count[record_index] = optional_identifier(fields, P::count);
    records.cpp_projection[record_index] = cpp_projection;
    records.bit_width[record_index] = bit_width;
    records.signedness[record_index] = schema::EnumSignedness::unspecified;
    if (auto const signedness{fields.optional(P::signed_)}) {
        records.signedness[record_index] = syntax_.evaluator().boolean(*signedness, "signed")
                                             ? schema::EnumSignedness::signed_
                                             : schema::EnumSignedness::unsigned_;
    }

    records.enum_array[record_index] = boolean_or(fields, P::enum_array);
    records.native_api[record_index] = boolean_or(fields, P::native_api);
    records.helpers[record_index] = declarations.range(helpers);
    if (auto const ordering{fields.optional(P::ordering)}) {
        if (syntax_.is_list(*ordering)) {
            records.ordering[record_index] = lispb::LanguageKeyword::priority;
            std::vector<StringId> groups;
            for (auto const group : syntax_.children(*ordering)) {
                groups.push_back(syntax_.identifier(group, "ordering group"));
            }

            records.group_order[record_index] = declarations.range(groups);
        } else {
            auto const mode{syntax_.keyword(*ordering, "enum ordering", is_schema_enum_ordering)};
            if (mode == lispb::LanguageKeyword::priority) {
                syntax_.fail(*ordering, "group priority ordering requires a list");
            }

            records.ordering[record_index] = mode;
        }
    }

    order_enum_values(declarations, record_id);
    return record_id;
}

auto SchemaAnalyzer::analyze_facade_target_storage(lispb::FormId const form) -> bool {
    auto const value{std::string{syntax_.text(form, "facade target storage")}};
    if (syntax_.keyword(form) == LanguageKeyword::pointer) {
        return false;
    }

    if (syntax_.keyword(form) == LanguageKeyword::reference) {
        return true;
    }

    syntax_.fail(form, std::format("expected 'pointer' or 'reference'; got '{}'", value));
}

auto SchemaAnalyzer::analyze_facade_access(lispb::Fields const& fields,
                                           lispb::LanguageKeyword const key,
                                           lispb::LanguageKeyword const fallback)
    -> lispb::LanguageKeyword {
    auto const property{to_serialized_string(key)};
    auto const form{fields.optional(key)};
    if (!form) {
        return fallback;
    }

    static_cast<void>(syntax_.text(*form, property));
    auto const value{syntax_.keyword(*form)};
    if (value && is_cpp_access(*value)) {
        return *value;
    }

    syntax_.fail(*form, "facade access must be public, protected or private");
}

auto SchemaAnalyzer::analyze_facade_method(Declarations& declarations,
                                           lispb::FormId const form,
                                           std::optional<lispb::LanguageKeyword> const access)
    -> FacadeMethodId {
    Fields const method{syntax_, form, LanguageKeyword::method, 2};
    method.validate(is_schema_facade_method_properties, is_schema_facade_method_declarations);
    std::vector<ParameterId> parameters;
    for (auto const parameter : method.declarations()) {
        parameters.push_back(analyze_parameter(declarations, parameter));
    }

    auto& records{declarations.facade_methods};
    auto const id{records.append()};
    records.name[id] = syntax_.identifier(method.positional(0), "facade method name");
    records.return_type[id] = analyze_type_ref(declarations, method.positional(1));
    records.parameters[id] = declarations.range(parameters);
    records.is_const[id] = boolean_or(method, P::const_);
    records.is_noexcept[id] = boolean_or(method, P::noexcept_);
    records.target_name[id] = optional_identifier(method, P::target_name);
    records.access[id] = access;
    return id;
}

auto SchemaAnalyzer::analyze_facade_friend_kind(lispb::Fields const& fields)
    -> lispb::LanguageKeyword {
    auto const form{fields.optional(P::friend_kind)};
    if (!form) {
        return lispb::LanguageKeyword::class_;
    }

    auto const kind{syntax_.keyword(*form, "friend kind", is_cpp_record_kind)};
    if (kind == lispb::LanguageKeyword::union_) {
        syntax_.fail(*form, "facade friend_kind must be class or struct");
    }

    return kind;
}

auto SchemaAnalyzer::analyze_facade(Declarations& declarations, lispb::FormId const form)
    -> DeclarationHandle {
    Fields const fields{syntax_, form, LanguageKeyword::facade, 3};
    fields.validate(is_schema_facade_properties, is_schema_facade_declarations);
    std::vector<FacadeMethodId> methods;
    for (auto const declaration : fields.declarations()) {
        auto const head{syntax_.head_keyword(declaration)};
        if (head == LanguageKeyword::method) {
            methods.push_back(analyze_facade_method(declarations, declaration));
            continue;
        }

        auto const access{*head};
        Fields const group{syntax_, declaration, *head, 0};
        group.validate(nullptr, is_schema_facade_access_section_declarations);
        for (auto const method : group.declarations()) {
            methods.push_back(analyze_facade_method(declarations, method, access));
        }
    }

    auto reference_target{false};
    if (auto const value{fields.optional(P::target_storage)}) {
        reference_target = analyze_facade_target_storage(*value);
    }

    auto& records{declarations.facades};
    auto const record_id{records.append()};
    auto const record_index{records.index(record_id)};
    records.name[record_index] = syntax_.identifier(fields.positional(0), "facade name");
    records.target_type[record_index] = analyze_type_ref(declarations, fields.positional(1));
    records.target_member_name[record_index] =
        syntax_.identifier(fields.positional(2), "facade target member name");
    records.methods[record_index] = declarations.range(methods);
    records.validation_lines[record_index] =
        declarations.range(cpp_lines_or(fields, P::validation));
    records.validation_dependencies[record_index] =
        declarations.range(identifier_list_or(fields, P::validation_dependencies));
    records.export_specifier[record_index] = analyze_export_specifier(fields);
    records.bind_access[record_index] =
        analyze_facade_access(fields, P::bind_access, lispb::LanguageKeyword::public_);
    records.method_access[record_index] =
        analyze_facade_access(fields, P::method_access, lispb::LanguageKeyword::public_);
    records.target_access[record_index] =
        analyze_facade_access(fields, P::target_access, lispb::LanguageKeyword::private_);
    records.friends[record_index] = declarations.range(text_id_list_or(fields, P::friends));
    records.friend_kind[record_index] = analyze_facade_friend_kind(fields);
    records.definitions_in_source[record_index] = boolean_or(fields, P::definitions_in_source);
    records.reference_target[record_index] = reference_target;
    return record_id;
}

auto SchemaAnalyzer::analyze_control(Declarations& declarations, lispb::FormId const form)
    -> SettingControlId {
    Fields const fields{syntax_, form, LanguageKeyword::control, 1};
    fields.validate(is_schema_control_properties);
    auto const kind{
        syntax_.keyword(fields.positional(0), "setting control kind", is_schema_setting_control)};
    auto optional_number = [&](lispb::LanguageKeyword const key) -> std::optional<double> {
        auto const name{to_serialized_string(key)};
        auto const value{fields.optional(key)};
        if (!value) {
            return std::nullopt;
        }
        if (kind == lispb::LanguageKeyword::integer_range) {
            return syntax_.evaluator().bounded_integer(*value, name);
        }
        return syntax_.evaluator().number(*value, name);
    };
    auto& records{declarations.setting_controls};
    auto const record_id{records.append()};
    auto const record_index{records.index(record_id)};
    records.kind[record_index] = kind;
    records.options_provider[record_index] = optional_text_id(fields, P::options_provider);
    records.availability_provider[record_index] =
        optional_text_id(fields, P::availability_provider);
    records.minimum[record_index] = optional_number(P::min);
    records.maximum[record_index] = optional_number(P::max);
    records.step[record_index] = optional_number(P::step);
    records.custom_row[record_index] = optional_text_id(fields, P::custom_row);
    return record_id;
}

auto SchemaAnalyzer::resolve_settings_storage(Declarations const& declarations,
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
            if (id.kind() == DeclarationKind::record && declarations.records.name[id] == storage) {
                return {id, owner};
            }
        }
    }

    syntax_.fail(form, "Declare the settings storage record before the settings module");
}

auto SchemaAnalyzer::analyze_setting(Declarations& declarations,
                                     lispb::FormId const form,
                                     DeclarationHandle storage,
                                     std::optional<StringId> scope) -> SettingId {
    Fields const fields{syntax_, form, LanguageKeyword::setting, 2};
    fields.validate(is_schema_setting_properties, is_schema_setting_declarations);
    if (fields.declarations().size() != 1) {
        syntax_.fail(form, "setting requires exactly one control declaration");
    }

    auto& records{declarations.settings};
    auto const record_id{records.append()};
    auto const record_index{records.index(record_id)};
    records.name[record_index] = syntax_.identifier(fields.positional(0), "setting name");
    records.label[record_index] = syntax_.text_id(fields.positional(1), "setting label");
    records.tooltip[record_index] = optional_text_id(fields, P::tooltip);
    records.category[record_index] =
        syntax_.identifier(fields.required(P::category), "setting category");
    auto const groups{declarations.items(declarations.records.members[storage])};
    auto const& children{declarations.child_occurrences};
    auto const group{std::ranges::find(groups,
                                       records.category[record_index],
                                       [&](ChildOccurrenceId id) { return children.name[id]; })};
    if (group == groups.end()) {
        syntax_.fail(form, "Setting category has no matching state record member");
    }

    auto const group_type{declarations.type_refs.unprefixed(children.type[*group])};
    auto const category_record{
        resolve_settings_storage(declarations, form, group_type, scope).record};
    std::optional<ChildOccurrenceId> member;
    auto bind = [&](ChildOccurrenceId field, std::optional<StringId> packed_storage) {
        if (children.name[field] != records.name[record_index]) {
            return;
        }
        if (member) {
            syntax_.fail(form, "Setting matches multiple state record members");
        }
        member = field;
        records.packed_storage[record_index] = packed_storage;
    };
    for (auto const field : declarations.items(declarations.records.members[category_record])) {
        if (children.member_visibility[field] == MemberVisibility::inline_members) {
            auto const type{declarations.type_refs.unprefixed(children.type[field])};
            auto const nested{resolve_settings_storage(declarations, form, type, scope).record};
            for (auto const logical : declarations.items(declarations.records.members[nested])) {
                bind(logical, children.name[field]);
            }
        } else {
            bind(field, std::nullopt);
        }
    }
    if (!member) {
        syntax_.fail(form, "Setting has no matching state record member");
    }

    records.value_type[record_index] = children.type[*member];
    records.device[record_index] = fields.optional(P::device).has_value()
                                     ? syntax_.keyword(*fields.optional(P::device),
                                                       "setting device",
                                                       is_schema_setting_device)
                                     : lispb::LanguageKeyword::shared;
    records.control[record_index] = analyze_control(declarations, fields.declarations().front());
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

auto SchemaAnalyzer::analyze_record_member(Declarations& declarations, lispb::FormId const form)
    -> ChildOccurrenceId {
    Fields const fields{syntax_, form, LanguageKeyword::member, 2};
    fields.validate(is_schema_record_member_properties, is_schema_record_member_declarations);
    auto const count{fields.optional(P::count)};
    std::optional<SemanticRelationId> relationship;
    for (auto const declaration : fields.declarations()) {
        if (relationship) {
            syntax_.fail(declaration, "member may have only one relationship");
        }
        relationship = analyze_relation(declarations, declaration);
    }

    auto& records{declarations.child_occurrences};
    auto const record_id{records.append()};
    auto const record_index{records.index(record_id)};
    records.name[record_index] = syntax_.identifier(fields.positional(0), "record member name");
    records.type[record_index] = analyze_type_ref(declarations, fields.positional(1));
    records.count[record_index] =
        !count.has_value()
            ? std::nullopt
            : std::optional<std::uint64_t>{unsigned_integer(*count, "record member count")};
    records.relationship[record_index] = relationship;
    records.initializer[record_index] = analyze_initializer(declarations, fields, P::initializer);
    records.tag[record_index] = optional_identifier(fields, P::tag);
    records.case_label[record_index] = optional_identifier(fields, P::case_);
    if (auto const key{fields.optional(P::enum_accessor)}) {
        if (!syntax_.is_list(*key) || syntax_.children(*key).size() != 2) {
            syntax_.fail(*key, "expected :enum-accessor (@Enum Enumerator)");
        }

        auto const parts{syntax_.children(*key)};
        if (syntax_.is_list(parts[0]) || !syntax_.reference_name(parts[0])) {
            syntax_.fail(parts[0], "expected a Lispb @enum reference");
        }
        records.enum_accessor[record_index] =
            EnumAccessorKey{analyze_type_ref(declarations, parts[0]),
                            syntax_.identifier(parts[1], "accessor enumerator")};
    }
    if (auto const bits{fields.optional(P::bits)}) {
        if (!is_auto_width(syntax_, *bits)) {
            records.bits[record_index] =
                static_cast<std::uint32_t>(bounded_integer(syntax_, *bits, "member bits", 1, 64));
        }
    }

    if (auto const value{fields.optional(P::default_)}) {
        records.default_value[record_index] = packed_integer(*value, "member default");
    }

    auto& s7{records.s7[record_index]};
    if (boolean_or(fields, P::inline_members)) {
        records.member_visibility[record_index] = MemberVisibility::inline_members;
    }

    s7.default_expression =
        analyze_initializer(declarations, fields, P::s7_default).value_or(SchemaInitializer{});
    if (auto const name_form{fields.optional(P::s7_name)}) {
        s7.name = syntax_.text_id(*name_form, "S7 member name");
        s7.flags.set_has_name(true);
    }
    s7.flags.set_exclude(boolean_or(fields, P::s7_exclude));
    s7.flags.set_required(boolean_or(fields, P::required));
    s7.flags.set_nonzero(boolean_or(fields, P::nonzero));
    s7.flags.set_positive(boolean_or(fields, P::positive));
    s7.flags.set_nonnegative(boolean_or(fields, P::nonnegative));
    s7.flags.set_finite(boolean_or(fields, P::finite));
    s7.flags.set_nonempty(boolean_or(fields, P::nonempty));
    auto bound = [&](lispb::LanguageKeyword key) -> S7Bound {
        auto const operand{fields.optional(key)};
        if (!operand) {
            return {};
        }
        auto const id{evaluator_.evaluate(*operand)};
        if (evaluator_.is_float(id)) {
            return {.kind = BoundKind::float64, .float64 = evaluator_.float_as_double(id)};
        }
        if (id.kind() != lispb::ValueKind::integer) {
            syntax_.fail(*operand, "expected a numeric bound");
        }
        auto const integer{evaluator_.integer(id)};
        if (integer.negative && !packed_integer_as_signed(integer)) {
            syntax_.fail(*operand, "S7 integer bound is below the signed 64-bit range");
        }
        return {.kind = BoundKind::integer, .integer = integer};
    };
    s7.minimum = bound(P::minimum);
    s7.maximum = bound(P::maximum);
    if (s7.minimum.kind != BoundKind::absent && s7.maximum.kind != BoundKind::absent &&
        bound_exceeds(s7.minimum, s7.maximum)) {
        syntax_.fail(form, "S7 field minimum exceeds maximum");
    }

    return record_id;
}

auto SchemaAnalyzer::analyze_record(Declarations& declarations, lispb::FormId const form)
    -> DeclarationHandle {
    Fields const fields{syntax_, form, LanguageKeyword::record, 1};
    fields.validate(is_schema_record_properties, is_schema_record_declarations);
    auto comparison{lispb::LanguageKeyword::none};
    if (auto const value{fields.optional(P::comparison)}) {
        comparison = syntax_.keyword(*value, "record comparison", is_schema_comparison);
        if (comparison == lispb::LanguageKeyword::none) {
            syntax_.fail(*value, "expected equality or three-way");
        }
    }

    std::vector<FunctionSchemaId> functions;
    std::vector<ChildOccurrenceId> members;
    std::vector<RecordGroup> groups;
    members.reserve(fields.declarations().size());
    for (auto const declaration : fields.declarations()) {
        if (syntax_.head_keyword(declaration) == LanguageKeyword::function) {
            functions.push_back(analyze_function(declarations, declaration));
        } else if (syntax_.head_keyword(declaration) == LanguageKeyword::reserved) {
            members.push_back(analyze_reserved(declarations, declaration));
        } else if (syntax_.head_keyword(declaration) == LanguageKeyword::member) {
            members.push_back(analyze_record_member(declarations, declaration));
        } else if (syntax_.head_keyword(declaration) == LanguageKeyword::group) {
            auto const parts{syntax_.children(declaration)};
            if (parts.size() < 3) {
                syntax_.fail(declaration, "expected (group Name member ...)");
            }

            std::vector<StringId> names;
            for (auto const member : parts.subspan(2)) {
                names.push_back(syntax_.identifier(member, "record group member"));
            }
            groups.push_back(
                {syntax_.identifier(parts[1], "record group name"), declarations.range(names)});
        }
    }

    auto& records{declarations.records};
    auto const record_id{records.append()};
    auto const record_index{records.index(record_id)};
    records.name[record_index] = syntax_.identifier(fields.positional(0), "record name");
    records.members[record_index] = declarations.range(members);
    records.groups[record_index] = declarations.range(groups);
    records.cpp_projection[record_index] = analyze_projections(declarations, fields);
    if (auto const layout{fields.optional(P::layout)}) {
        records.layout[record_index] = syntax_.keyword(*layout, "layout", is_schema_layout);
    }

    if (auto const bits{fields.optional(P::bits)}) {
        records.bits[record_index] =
            static_cast<std::uint32_t>(bounded_integer(syntax_, *bits, "record bits", 1, 64));
    }

    if (auto const invalid{fields.optional(P::invalid_value)}) {
        records.invalid_value[record_index] = unsigned_integer(*invalid, "invalid value");
    }

    if (auto const order{fields.optional(P::bit_order)}) {
        records.bit_order[record_index] = syntax_.keyword(*order, "bit order", is_schema_bit_order);
    }

    if (auto const order{fields.optional(P::byte_order)}) {
        records.byte_order[record_index] =
            syntax_.keyword(*order, "byte order", is_schema_byte_order);
    }

    records.export_specifier[record_index] = analyze_export_specifier(fields);
    records.comparison[record_index] = comparison;
    records.comparison_noexcept[record_index] = boolean_or(fields, P::comparison_noexcept);
    records.constraint_policy[record_index] = optional_identifier(fields, P::constraint_policy);
    records.generate_member_names[record_index] = boolean_or(fields, P::generate_member_names);
    records.generate_s7_writer[record_index] = boolean_or(fields, P::generate_s7_writer);
    records.s7_writer_includes[record_index] =
        declarations.range(text_id_list_or(fields, P::s7_writer_includes));
    if (boolean_or(fields, P::generate_s7_reader)) {
        records.s7_tag[record_index] = syntax_.text_id(fields.required(P::s7_tag), "S7 record tag");
        records.s7_positional[record_index] = boolean_or(fields, P::s7_positional);
        records.s7_constructor[record_index] = boolean_or(fields, P::s7_constructor, true);
        records.s7_reader_includes[record_index] =
            declarations.range(text_id_list_or(fields, P::s7_reader_includes));
    } else if (fields.optional(P::s7_tag) || fields.optional(P::s7_reader_includes) ||
               fields.optional(P::s7_positional) || fields.optional(P::s7_constructor) ||
               records.generate_s7_writer[record_index] || fields.optional(P::s7_writer_includes)) {
        syntax_.fail(form, "S7 reader options require generate-s7-reader true");
    }

    records.functions[record_index] = declarations.range(functions);
    return record_id;
}

auto SchemaAnalyzer::analyze_union(Declarations& declarations, lispb::FormId const form)
    -> DeclarationHandle {
    Fields const fields{syntax_, form, LanguageKeyword::union_, 1, true};
    fields.validate(is_schema_union_properties, is_schema_union_declarations);
    std::vector<ChildOccurrenceId> alternatives;
    for (auto const declaration : fields.declarations()) {
        if (syntax_.is_list(declaration) &&
            syntax_.head_keyword(declaration) == LanguageKeyword::projections) {
            continue;
        }

        if (syntax_.is_list(declaration) &&
            syntax_.head_keyword(declaration) == LanguageKeyword::member) {
            alternatives.push_back(analyze_record_member(declarations, declaration));
            continue;
        }

        auto& children{declarations.child_occurrences};
        auto const child{children.append()};
        if (syntax_.is_list(declaration)) {
            Fields const alternative{syntax_, declaration, LanguageKeyword::case_, 2};
            alternative.validate(is_schema_union_case_properties);
            children.case_label[child] =
                syntax_.identifier(alternative.positional(0), "case label");
            children.name[child] = *children.case_label[child];
            children.type[child] = analyze_type_ref(declarations, alternative.positional(1));
            if (auto const bits{alternative.optional(P::bits)}) {
                children.bits[child] =
                    static_cast<std::uint32_t>(bounded_integer(syntax_, *bits, "case bits", 1, 64));
            }

            if (auto const count{alternative.optional(P::count)}) {
                children.count[child] = unsigned_integer(*count, "case count");
            }
        } else {
            children.type[child] = analyze_type_ref(declarations, declaration);
            children.name[child] = syntax_.reference_name(declaration)->name;
        }

        alternatives.push_back(child);
    }

    auto& records{declarations.unions};
    auto const record_id{records.append()};
    records.name[record_id] = syntax_.identifier(fields.positional(0), "union name");
    records.alternatives[record_id] = declarations.range(alternatives);
    records.export_specifier[record_id] = analyze_export_specifier(fields);
    records.cpp_projection[record_id] = analyze_projections(declarations, fields);
    if (auto const layout{fields.optional(P::layout)}) {
        records.layout[record_id] = syntax_.keyword(*layout, "layout", is_schema_layout);
    }

    if (auto const bits{fields.optional(P::bits)}) {
        records.bits[record_id] =
            static_cast<std::uint32_t>(bounded_integer(syntax_, *bits, "union bits", 1, 64));
    }

    return record_id;
}

auto SchemaAnalyzer::analyze_tagged_union(Declarations& declarations, FormId const form)
    -> DeclarationHandle {
    Fields const fields{syntax_, form, LanguageKeyword::tagged_union, 1};
    fields.validate(is_schema_tagged_union_properties, is_schema_tagged_union_declarations);
    if (auto const layout{fields.optional(P::layout)};
        layout && syntax_.keyword(*layout, "tagged union layout", is_schema_layout) !=
                      LanguageKeyword::packed) {
        syntax_.fail(*layout, "tagged unions require packed layout");
    }

    auto& unions{declarations.tagged_unions};
    auto const id{unions.append()};
    unions.name[id] = syntax_.identifier(fields.positional(0), "tagged union name");
    unions.cpp_projection[id] = analyze_projections(declarations, fields);
    unions.export_specifier[id] = analyze_export_specifier(fields);
    if (auto const bits{fields.optional(P::bits)}) {
        unions.bits[id] =
            static_cast<std::uint32_t>(bounded_integer(syntax_, *bits, "tagged union bits", 1, 64));
    }

    std::optional<FormId> tag_form;
    std::vector<ChildOccurrenceId> cases;
    std::vector<EnumeratorId> values;
    for (auto const declaration : fields.declarations()) {
        auto const head{syntax_.head_keyword(declaration)};
        if (head == LanguageKeyword::tag) {
            if (tag_form) {
                syntax_.fail(declaration, "tagged union has more than one tag");
            }
            tag_form = declaration;
            continue;
        }
        if (head != LanguageKeyword::case_) {
            continue;
        }

        auto const forms{syntax_.children(declaration)};
        auto const has_payload{forms.size() > 2 &&
                               syntax_.kind(forms[2]) != lispb::TokenKind::attribute};
        Fields const alternative{
            syntax_, declaration, LanguageKeyword::case_, has_payload ? 2U : 1U};
        auto const value{analyze_enumerator(declarations, alternative)};
        values.push_back(value);
        auto& children{declarations.child_occurrences};
        auto const child{children.append()};
        children.name[child] = declarations.enumerators.name[value];
        children.case_label[child] = children.name[child];
        if (has_payload) {
            children.type[child] = analyze_type_ref(declarations, alternative.positional(1));
        }
        cases.push_back(child);
    }

    if (cases.empty()) {
        syntax_.fail(form, "tagged union requires at least one case");
    }
    unions.case_values[id] = declarations.range(values);
    auto& enums{declarations.enums};
    DeclarationHandle tag{};
    if (tag_form) {
        tag = analyze_enum(declarations, *tag_form, std::move(values));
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

auto SchemaAnalyzer::analyze_integer_scalar(Declarations& declarations, lispb::FormId const form)
    -> DeclarationHandle {
    Fields const fields{syntax_, form, LanguageKeyword::integer_scalar, 1};
    fields.validate(is_schema_integer_scalar_properties, is_schema_integer_scalar_declarations);

    std::optional<std::uint32_t> bit_width;
    if (auto const width{fields.optional(P::bit_width)}) {
        if (!is_auto_width(syntax_, *width)) {
            auto const parsed{bounded_integer(syntax_, *width, "integer scalar bit width", 1, 64)};
            bit_width = static_cast<std::uint32_t>(parsed);
        }
    }

    std::vector<PackedNamedCodeId> named_codes;
    named_codes.reserve(fields.declarations().size());
    std::optional<SemanticRelationId> relationship;
    for (auto const declaration : fields.declarations()) {
        if (syntax_.head_keyword(declaration) == LanguageKeyword::projections) {
            continue;
        }

        if (syntax_.head_keyword(declaration) == LanguageKeyword::relation) {
            if (relationship.has_value()) {
                syntax_.fail(declaration, "integer scalar may have only one relationship");
            }
            relationship = analyze_relation(declarations, declaration);
            continue;
        }

        Fields const code{syntax_, declaration, LanguageKeyword::code, 1};
        code.validate(is_schema_integer_scalar_code_properties);
        {
            auto& records{declarations.packed_named_codes};
            auto const record_id{records.append()};
            auto const record_index{records.index(record_id)};
            records.name[record_index] =
                syntax_.identifier(code.positional(0), "integer scalar code name");
            records.value[record_index] =
                packed_integer(code.required(P::value), "integer scalar code value");
            records.sentinel[record_index] = boolean_or(code, P::sentinel);
            named_codes.push_back(record_id);
        }
    }

    std::vector<lispb::LanguageKeyword> operators;
    if (auto const list{fields.optional(P::operators)}) {
        if (!syntax_.is_list(*list)) {
            syntax_.fail(*list, "operators must be a list");
        }
        for (auto const item : syntax_.children(*list)) {
            auto const op{
                syntax_.keyword(item, "integer scalar operator", is_schema_scalar_operator)};
            if (std::ranges::contains(operators, op)) {
                syntax_.fail(item, "duplicate integer scalar operator");
            }
            operators.push_back(op);
        }
    }

    auto& records{declarations.integer_scalars};
    auto const record_id{records.append()};
    auto const record_index{records.index(record_id)};
    records.name[record_index] = syntax_.identifier(fields.positional(0), "integer scalar name");
    auto const signedness{boolean_or(fields, P::signed_)};
    records.signedness[record_index] = signedness;
    auto const minimum_form{fields.optional(P::minimum)};
    auto const maximum_form{fields.optional(P::maximum)};
    if (!bit_width && (!minimum_form || !maximum_form)) {
        syntax_.fail(form, "integer scalar requires :bit-width or both :minimum and :maximum");
    }

    auto const width{bit_width.value_or(64)};
    auto const magnitude_bits{width - (signedness ? 1U : 0U)};
    auto const maximum{magnitude_bits == 64 ? std::numeric_limits<std::uint64_t>::max()
                                            : (std::uint64_t{1} << magnitude_bits) - 1};
    records.minimum_value[record_index] =
        minimum_form ? packed_integer(*minimum_form, "integer scalar minimum")
                     : PackedIntegerValue::from_parts(
                           signedness, signedness ? std::uint64_t{1} << magnitude_bits : 0);
    records.maximum_value[record_index] =
        maximum_form ? packed_integer(*maximum_form, "integer scalar maximum")
                     : PackedIntegerValue{maximum};
    records.bit_width[record_index] = bit_width;
    records.named_codes[record_index] = declarations.range(named_codes);
    records.operators[record_index] = declarations.range(operators);
    records.relationship[record_index] = relationship;
    records.cpp_projection[record_index] = analyze_projections(declarations, fields);
    return record_id;
}

auto SchemaAnalyzer::analyze_linear_quantized(Declarations& declarations, lispb::FormId const form)
    -> DeclarationHandle {
    Fields const fields{syntax_, form, LanguageKeyword::linear_quantized, 1};
    fields.validate(is_schema_linear_quantized_properties, is_schema_linear_quantized_declarations);

    auto clipping{lispb::LanguageKeyword::reject};
    if (auto const value{fields.optional(P::clipping)}) {
        static_cast<void>(syntax_.text(*value, "linear quantization clipping policy"));
        auto const parsed{syntax_.keyword(*value)};
        if (!parsed || !is_schema_clipping(*parsed)) {
            syntax_.fail(*value, "linear quantization clipping must be reject or clamp");
        }
        clipping = *parsed;
    }

    auto const bits{
        bounded_integer(syntax_, fields.required(P::bits), "linear quantization bit width", 1, 64)};
    auto const reserved{fields.optional(P::reserved_codes)};
    auto& records{declarations.linear_quantizeds};
    auto const record_id{records.append()};
    auto const record_index{records.index(record_id)};
    records.name[record_index] =
        syntax_.identifier(fields.positional(0), "linear quantization name");
    records.source[record_index] = analyze_type_ref(declarations, fields.required(P::source));
    records.bit_width[record_index] = static_cast<std::uint32_t>(bits);
    records.reserved_codes[record_index] =
        reserved.has_value()
            ? unsigned_integer(*reserved, "linear quantization reserved code count")
            : 0;
    records.clipping[record_index] = clipping;
    records.cpp_projection[record_index] = analyze_projections(declarations, fields);
    return record_id;
}

auto SchemaAnalyzer::analyze_integer_varint(Declarations& declarations, lispb::FormId const form)
    -> DeclarationHandle {
    Fields const fields{syntax_, form, LanguageKeyword::integer_varint, 1};
    fields.validate(is_schema_integer_varint_properties, is_schema_integer_varint_declarations);

    auto const encoding{syntax_.keyword(
        fields.required(P::encoding), "integer varint encoding", is_schema_varint_encoding)};

    auto& records{declarations.integer_varints};
    auto const record_id{records.append()};
    auto const record_index{records.index(record_id)};
    records.name[record_index] = syntax_.identifier(fields.positional(0), "integer varint name");
    records.source[record_index] = analyze_type_ref(declarations, fields.required(P::source));
    records.encoding[record_index] = encoding;
    records.cpp_projection[record_index] = analyze_projections(declarations, fields);
    return record_id;
}

auto SchemaAnalyzer::analyze_fixed_point(Declarations& declarations, lispb::FormId const form)
    -> DeclarationHandle {
    Fields const fields{syntax_, form, LanguageKeyword::fixed_point, 1};
    fields.validate(is_schema_fixed_point_properties, is_schema_fixed_point_declarations);

    auto const total_bits{
        bounded_integer(syntax_, fields.required(P::total_bits), "fixed-point total width", 1, 64)};
    auto const representation{fields.required(P::form)};
    auto const kind{syntax_.head_keyword(representation)};
    if (!kind || !is_schema_fixed_point_form(*kind)) {
        syntax_.fail(representation, "fixed-point form must be binary-point or range");
    }

    Fields const form_fields{syntax_, representation, *kind, 0};

    auto rounding{lispb::LanguageKeyword::nearest_even};
    if (auto const value{fields.optional(P::rounding)}) {
        static_cast<void>(syntax_.text(*value, "fixed-point rounding policy"));
        auto const parsed{syntax_.keyword(*value)};
        if (!parsed || !is_schema_rounding(*parsed)) {
            syntax_.fail(*value, "fixed-point rounding must be nearest-even or toward-zero");
        }
        rounding = *parsed;
    }

    auto& records{declarations.fixed_points};
    auto const record_id{records.append()};
    auto const record_index{records.index(record_id)};
    records.name[record_index] = syntax_.identifier(fields.positional(0), "fixed-point name");
    records.form[record_index] = *kind;
    records.total_bits[record_index] = static_cast<std::uint32_t>(total_bits);
    records.rounding[record_index] = rounding;
    if (*kind == lispb::LanguageKeyword::binary_point) {
        form_fields.validate(is_schema_binary_point_properties);
        records.signedness[record_index] =
            syntax_.evaluator().boolean(form_fields.required(P::signed_), "fixed-point signedness");
        records.fractional_bits[record_index] =
            static_cast<std::uint32_t>(bounded_integer(syntax_,
                                                       form_fields.required(P::fractional_bits),
                                                       "fixed-point fractional width",
                                                       0,
                                                       64));
    } else {
        form_fields.validate(is_schema_fixed_point_range_properties);
        auto endpoint = [&](lispb::LanguageKeyword key) -> double {
            auto const operand{form_fields.required(key)};
            auto const id{evaluator_.evaluate(operand)};
            if (evaluator_.is_float(id)) {
                return evaluator_.float_as_double(id);
            }
            if (id.kind() != lispb::ValueKind::integer) {
                syntax_.fail(operand, "expected a numeric fixed-point bound");
            }
            auto const integer{evaluator_.integer(id)};
            auto const magnitude{static_cast<double>(integer.magnitude)};
            return integer.negative ? -magnitude : magnitude;
        };
        records.minimum_value[record_index] = endpoint(P::minimum);
        records.maximum_value[record_index] = endpoint(P::maximum);
    }

    records.cpp_projection[record_index] = analyze_projections(declarations, fields);
    return record_id;
}

auto SchemaAnalyzer::analyze_mini_float(Declarations& declarations, lispb::FormId const form)
    -> DeclarationHandle {
    Fields const fields{syntax_, form, LanguageKeyword::mini_float, 1};
    fields.validate(is_schema_mini_float_properties, is_schema_mini_float_declarations);

    auto const sign_bits{
        bounded_integer(syntax_, fields.required(P::sign_bits), "mini-float sign width", 0, 1)};
    auto const exponent_bits{bounded_integer(
        syntax_, fields.required(P::exponent_bits), "mini-float exponent width", 2, 15)};
    auto const significand_bits{bounded_integer(
        syntax_, fields.required(P::significand_bits), "mini-float significand width", 0, 62)};
    if (sign_bits + exponent_bits + significand_bits > 64) {
        syntax_.fail(form, "mini-float total width must not exceed 64 bits");
    }

    auto const exponent_bias{bounded_integer(
        syntax_, fields.required(P::bias), "mini-float exponent bias", -32'768, 32'767)};

    auto& records{declarations.mini_floats};
    auto const record_id{records.append()};
    auto const record_index{records.index(record_id)};
    records.name[record_index] = syntax_.identifier(fields.positional(0), "mini-float name");
    records.sign_bits[record_index] = static_cast<std::uint32_t>(sign_bits);
    records.exponent_bits[record_index] = static_cast<std::uint32_t>(exponent_bits);
    records.significand_bits[record_index] = static_cast<std::uint32_t>(significand_bits);
    records.exponent_bias[record_index] = exponent_bias;
    records.cpp_projection[record_index] = analyze_projections(declarations, fields);
    return record_id;
}

auto SchemaAnalyzer::analyze_optional_sentinel(Declarations& declarations, lispb::FormId const form)
    -> DeclarationHandle {
    Fields const fields{syntax_, form, LanguageKeyword::optional_sentinel, 1};
    fields.validate(is_schema_optional_sentinel_properties,
                    is_schema_optional_sentinel_declarations);

    auto& records{declarations.optional_sentinels};
    auto const record_id{records.append()};
    auto const record_index{records.index(record_id)};
    records.name[record_index] = syntax_.identifier(fields.positional(0), "optional sentinel name");
    records.source[record_index] = analyze_type_ref(declarations, fields.required(P::source));
    records.sentinel[record_index] =
        syntax_.identifier(fields.required(P::sentinel), "optional sentinel code");
    records.cpp_projection[record_index] = analyze_projections(declarations, fields);
    return record_id;
}

auto SchemaAnalyzer::analyze_optional_presence_bit(Declarations& declarations,
                                                   lispb::FormId const form) -> DeclarationHandle {
    Fields const fields{syntax_, form, LanguageKeyword::optional_presence_bit, 1};
    fields.validate(is_schema_optional_presence_bit_properties,
                    is_schema_optional_presence_bit_declarations);

    auto& records{declarations.optional_presence_bits};
    auto const record_id{records.append()};
    auto const record_index{records.index(record_id)};
    records.name[record_index] =
        syntax_.identifier(fields.positional(0), "optional presence-bit name");
    records.source[record_index] = analyze_type_ref(declarations, fields.required(P::source));
    records.cpp_projection[record_index] = analyze_projections(declarations, fields);
    return record_id;
}

auto SchemaAnalyzer::analyze_normal_declaration(Declarations& declarations,
                                                lispb::FormId const form) -> DeclarationHandle {
    auto const head{syntax_.head_keyword(form)};
    auto const kind{head};
    if (kind) {
        switch (*kind) {
            default:
                break;
            case LanguageKeyword::enum_:
                return analyze_enum(declarations, form);
            case LanguageKeyword::integer_scalar:
                return analyze_integer_scalar(declarations, form);
            case LanguageKeyword::linear_quantized:
                return analyze_linear_quantized(declarations, form);
            case LanguageKeyword::integer_varint:
                return analyze_integer_varint(declarations, form);
            case LanguageKeyword::fixed_point:
                return analyze_fixed_point(declarations, form);
            case LanguageKeyword::mini_float:
                return analyze_mini_float(declarations, form);
            case LanguageKeyword::optional_sentinel:
                return analyze_optional_sentinel(declarations, form);
            case LanguageKeyword::optional_presence_bit:
                return analyze_optional_presence_bit(declarations, form);
            case LanguageKeyword::record:
                return analyze_record(declarations, form);
            case LanguageKeyword::union_:
                return analyze_union(declarations, form);
            case LanguageKeyword::tagged_union:
                return analyze_tagged_union(declarations, form);
            case LanguageKeyword::struct_:
                return analyze_soa(declarations, form);
            case LanguageKeyword::facade:
                return analyze_facade(declarations, form);
        }
    }

    syntax_.fail(form, std::format("unknown normal module declaration '{}'", syntax_.head(form)));
}

auto SchemaAnalyzer::analyze_module(Declarations& declarations, lispb::FormId const form)
    -> ModuleHandle {
    auto const head{syntax_.head_keyword(form)};
    if (head == LanguageKeyword::schema_module) {
        Fields const fields{syntax_, form, *head, 1};
        fields.validate(is_schema_schema_module_properties, is_schema_schema_module_declarations);
        auto& modules{declarations.normal_modules};
        auto const module{modules.append()};
        auto const module_index{modules.index(module)};
        modules.settings[module_index] = analyze_module_settings(declarations, fields);
        modules.s7_constructors[module_index] = boolean_or(fields, P::s7_constructors);
        std::vector<DeclarationHandle> module_declarations;
        std::optional<DiagnosticId> first_error;
        for (auto const declaration_id : fields.declarations()) {
            try {
                auto const declaration{declaration_id};
                module_declarations.push_back(
                    analyze_normal_declaration(declarations, declaration));
            } catch (lispb::SourceError const& error) {
                if (!first_error) {
                    first_error = error.diagnostic();
                }
            }
        }

        if (first_error) {
            throw lispb::SourceError{
                syntax_.sources().diagnostics(), syntax_.sources(), *first_error};
        }

        modules.declarations[module_index] = declarations.range(module_declarations);
        return module;
    }

    if (head == LanguageKeyword::settings_module) {
        Fields const fields{syntax_, form, *head, 1};
        fields.validate(is_schema_settings_module_properties,
                        is_schema_settings_module_declarations);
        auto const storage_form{fields.required(P::storage)};
        auto const storage_id{syntax_.identifier(storage_form, "settings storage record")};
        auto const* storage_ref{syntax_.reference_name(storage_form)};
        auto const storage{storage_ref ? storage_ref->spelling : storage_id};
        auto const [state, owner]{resolve_settings_storage(
            declarations, form, storage, optional_identifier(fields, P::namespace_))};
        std::vector<SettingCategoryId> categories;
        std::vector<SettingId> settings;
        std::optional<DiagnosticId> first_error;
        for (auto const declaration_id : fields.declarations()) {
            try {
                auto const declaration{declaration_id};
                if (syntax_.head_keyword(declaration) == LanguageKeyword::category) {
                    Fields const category{syntax_, declaration, LanguageKeyword::category, 2};
                    category.validate();
                    {
                        auto& records{declarations.setting_categories};
                        auto const record_id{records.append()};
                        auto const record_index{records.index(record_id)};
                        records.name[record_index] =
                            syntax_.identifier(category.positional(0), "category name");
                        records.label[record_index] =
                            syntax_.text_id(category.positional(1), "category label");
                        categories.push_back(record_id);
                    }
                } else {
                    settings.push_back(
                        analyze_setting(declarations,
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
            throw lispb::SourceError{
                syntax_.sources().diagnostics(), syntax_.sources(), *first_error};
        }

        auto& records{declarations.settings_modules};
        auto const record_id{records.append()};
        auto const record_index{records.index(record_id)};
        records.settings[record_index] = analyze_module_settings(declarations, fields);
        records.storage_module[record_index] = owner;
        records.state_name[record_index] = storage;
        records.export_specifier[record_index] = analyze_export_specifier(fields);
        records.categories[record_index] = declarations.range(categories);
        records.settings_list[record_index] = declarations.range(settings);
        return record_id;
    }

    if (head == LanguageKeyword::umbrella_module) {
        Fields const fields{syntax_, form, *head, 1};
        fields.validate(is_schema_umbrella_module_properties);
        auto& records{declarations.umbrella_modules};
        auto const record_id{records.append()};
        auto const record_index{records.index(record_id)};
        records.settings[record_index] = analyze_module_settings(declarations, fields);
        records.headers[record_index] =
            declarations.range(text_id_list(fields.required(P::headers), "umbrella headers"));
        return record_id;
    }

    syntax_.fail(form, std::format("unknown module declaration '{}'", syntax_.head(form)));
}

auto SchemaAnalyzer::analyze_external_integer(RegisteredTypes& registered, lispb::FormId const form)
    -> ExternalScalarId {
    auto& decls{registered.declarations};
    Fields const fields{syntax_, form, LanguageKeyword::integer, 0};
    fields.validate(is_schema_external_integer_properties, is_schema_external_integer_declarations);
    auto const width{syntax_.evaluator().bounded_integer(fields.required(P::bit_width),
                                                         "external integer bit width")};
    if (width < 1 || width > 64) {
        syntax_.fail(form, "external integer bit width must be in the range 1..64");
    }

    auto const signedness{
        syntax_.evaluator().boolean(fields.required(P::signed_), "external integer signedness")};
    auto const magnitude{std::uint64_t{1} << (width - 1)};
    auto const maximum{signedness    ? magnitude - 1
                       : width == 64 ? (std::numeric_limits<std::uint64_t>::max)()
                                     : (std::uint64_t{1} << width) - 1};
    auto minimum_value{signedness ? PackedIntegerValue::from_parts(true, magnitude)
                                  : PackedIntegerValue{0}};
    auto maximum_value{PackedIntegerValue{maximum}};
    if (auto const minimum{fields.optional(P::minimum)}) {
        minimum_value = packed_integer(*minimum, "external integer minimum");
    }

    if (auto const maximum_form{fields.optional(P::maximum)}) {
        maximum_value = packed_integer(*maximum_form, "external integer maximum");
    }

    std::vector<PackedNamedCodeId> named_codes;
    for (auto const declaration : fields.declarations()) {
        Fields const code{syntax_, declaration, LanguageKeyword::code, 1};
        code.validate(is_schema_external_integer_code_properties);
        {
            auto& records{decls.packed_named_codes};
            auto const record_id{records.append()};
            auto const record_index{records.index(record_id)};
            records.name[record_index] = syntax_.identifier(code.positional(0), "code name");
            records.value[record_index] = packed_integer(code.required(P::value), "code value");
            records.sentinel[record_index] = boolean_or(code, P::sentinel);
            named_codes.push_back(record_id);
        }
    }

    return registered.add_integer(signedness,
                                  minimum_value,
                                  maximum_value,
                                  static_cast<std::uint8_t>(width),
                                  decls.range(named_codes));
}

auto SchemaAnalyzer::analyze_type_definition(lispb::FormId const form, TypeRegistry& registry)
    -> TypeBinding {
    Fields const fields{syntax_, form, LanguageKeyword::type, 1};
    fields.validate(is_schema_type_definition_properties, is_schema_type_definition_declarations);
    ExternalScalarId semantics;
    auto& cpp_types{registry.cpp_types};
    auto const spelling{std::string{syntax_.text(fields.required(P::spelling), "type spelling")}};
    std::vector<cpp::TypeDependencyId> dependencies;
    if (auto const header{optional_text(fields, P::header)}) {
        dependencies.push_back(cpp_types.dependency(spelling, *header));
    }

    auto const type{cpp_types.add(spelling, dependencies)};
    if (auto const pass_by{fields.optional(P::pass_by)}) {
        cpp_types.set_parameter_passing(
            type, syntax_.keyword(*pass_by, "parameter passing", is_cpp_parameter_passing));
    }

    for (auto const declaration : fields.declarations()) {
        if (semantics.kind() != ExternalScalarKind::none) {
            syntax_.fail(declaration, "type may have only one scalar description");
        }

        if (syntax_.head_keyword(declaration) == LanguageKeyword::integer) {
            semantics = analyze_external_integer(registry.registered, declaration);
        } else {
            Fields const float_fields{syntax_, declaration, LanguageKeyword::floating_point, 0};
            float_fields.validate(is_schema_external_float_properties);
            semantics = registry.registered.add_float_format(syntax_.keyword(
                float_fields.required(P::format), "floating-point format", is_schema_float_format));
        }
    }

    return {syntax_.identifier(fields.positional(0), "type name"),
            registry.registered.append(type, semantics)};
}

}
