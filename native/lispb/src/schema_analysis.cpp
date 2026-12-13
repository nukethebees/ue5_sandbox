#include "schema_analysis.h"

#include "enum_ordering.h"

#include <lispb/cpp/access.h>
#include <lispb/cpp/cpp_types.h>
#include <lispb/cpp/indices.h>
#include <lispb/cpp/parameter_passing.h>
#include <lispb/cpp/record_kind.h>
#include <lispb/indices.h>
#include <lispb/schema.h>
#include <lispb/schema/declarations/child_occurrences.h>
#include <lispb/schema/declarations/cpp_projection.h>
#include <lispb/schema/declarations/declaration_handle.h>
#include <lispb/schema/declarations/declarations.h>
#include <lispb/schema/declarations/external_scalar_id.h>
#include <lispb/schema/declarations/external_scalar_kind.h>
#include <lispb/schema/declarations/fixed_point_rounding.h>
#include <lispb/schema/declarations/floating_point_format.h>
#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/declarations/integer_varint_encoding.h>
#include <lispb/schema/declarations/module_handle.h>
#include <lispb/schema/declarations/native_enum_helper.h>
#include <lispb/schema/declarations/packed_bit_order.h>
#include <lispb/schema/declarations/packed_byte_order.h>
#include <lispb/schema/declarations/packed_integer_value.h>
#include <lispb/schema/declarations/quantization_clipping.h>
#include <lispb/schema/declarations/record_comparison.h>
#include <lispb/schema/declarations/record_schemas.h>
#include <lispb/schema/declarations/registered_types.h>
#include <lispb/schema/declarations/schema_property.h>
#include <lispb/schema/declarations/semantic_relation_kind.h>
#include <lispb/schema/declarations/semantic_relation_unit.h>
#include <lispb/schema/declarations/setting_control_kind.h>
#include <lispb/schema/declarations/setting_device.h>
#include <lispb/schema/declarations/soa_member_kind.h>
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
using P = SchemaProperty;

namespace {
template <typename Enum>
auto parse_keyword(lispb::Syntax const& syntax,
                   FormId const form,
                   std::string_view const purpose,
                   std::optional<Enum> (*lookup)(std::string_view) noexcept) -> Enum {
    auto const name{syntax.text(form, purpose)};
    if (auto const value{lookup(name)}) {
        return *value;
    }

    syntax.fail(form, std::format("unknown {} '{}'", purpose, name));
}

auto is_auto_width(lispb::Syntax const& syntax, FormId const form) -> bool {
    return syntax.is_bare(form) && syntax.text(form) == "auto";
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

auto SchemaAnalyzer::optional_text_id(lispb::Fields const& fields, SchemaProperty const key)
    -> std::optional<lispb::StringId> {
    auto const name{to_serialized_string(key)};
    auto const value{fields.optional(name)};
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

auto SchemaAnalyzer::optional_identifier(lispb::Fields const& fields, SchemaProperty const key)
    -> std::optional<lispb::StringId> {
    auto const name{to_serialized_string(key)};
    auto const value{fields.optional(name)};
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

auto SchemaAnalyzer::text_id_list_or(lispb::Fields const& fields, SchemaProperty const key)
    -> std::vector<lispb::StringId> {
    auto const name{to_serialized_string(key)};
    auto const value{fields.optional(name)};
    return value ? text_id_list(*value, name) : std::vector<lispb::StringId>{};
}

auto SchemaAnalyzer::identifier_list_or(lispb::Fields const& fields, SchemaProperty const key)
    -> std::vector<lispb::StringId> {
    auto const name{to_serialized_string(key)};
    auto const value{fields.optional(name)};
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

auto SchemaAnalyzer::optional_text(lispb::Fields const& fields, SchemaProperty const key)
    -> std::optional<std::string> {
    auto const name{to_serialized_string(key)};
    auto const value{fields.optional(name)};
    return !value.has_value() ? std::nullopt
                              : std::optional<std::string>{std::string{syntax_.text(*value, name)}};
}

auto SchemaAnalyzer::cpp_lines_or(lispb::Fields const& fields, SchemaProperty const key)
    -> std::vector<lispb::StringId> {
    auto const name{to_serialized_string(key)};
    auto const value{fields.optional(name)};
    if (!value.has_value()) {
        return {};
    }

    if (syntax_.kind(*value) != lispb::TokenKind::raw_literal) {
        return text_id_list(*value, name);
    }

    if (syntax_.tag(*value) != "cpp") {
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
                                SchemaProperty const key,
                                bool const fallback) -> bool {
    auto const name{to_serialized_string(key)};
    auto const value{fields.optional(name)};
    return value ? syntax_.evaluator().boolean(*value, name) : fallback;
}

auto SchemaAnalyzer::analyze_type_ref(Declarations& declarations, lispb::FormId const form)
    -> TypeRefId {
    auto& records{declarations.type_refs};
    auto const record_id{records.append()};
    auto name_form{form};
    if (syntax_.is_list(form)) {
        Fields const fields{syntax_, form, "type-ref", 1};
        fields.validate({P::suffix, P::nested});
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
                                         SchemaProperty key) -> std::optional<SchemaInitializer> {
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
        auto const tag{key == P::s7_default ? "s7" : "cpp"};
        if (syntax_.tag(*form) != tag) {
            syntax_.fail(*form, std::format("expected a #{} initializer", tag));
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
    Fields const fields{syntax_, form, "parameter", 2};
    fields.validate({P::default_, P::pack});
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
    Fields const fields{syntax_, form, syntax_.head(form), 2};
    fields.validate({P::body,
                     P::append_columns,
                     P::dependencies,
                     P::trailing_return_type,
                     P::const_,
                     P::noexcept_,
                     P::static_,
                     P::inline_,
                     P::constexpr_,
                     P::nodiscard,
                     P::definition_in_source,
                     P::template_parameters,
                     P::requires_},
                    {"parameter"});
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
        boolean_or(fields, P::const_, syntax_.head(form) == "view-function" && !is_static)};
    if (syntax_.head(form) == "view-function" && !is_static && !is_const) {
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
    Fields const fields{syntax_, form, "member", 3};
    fields.validate({P::fixed_schema,
                     P::mask_field,
                     P::mask_dimensions,
                     P::equivalent_member,
                     P::equivalent_accessor},
                    {"relation"});
    auto const kind_name{syntax_.text(fields.positional(1), "member kind")};
    auto const parsed_kind{try_parse_serialized_soa_member_kind(kind_name)};
    if (!parsed_kind) {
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
    Fields const fields{syntax_, form, "struct", 1};
    fields.validate({P::export_specifier,
                     P::using_declarations,
                     P::equivalent_type,
                     P::equivalent_constructor,
                     P::layout_only,
                     P::field_mask_name,
                     P::field_enum_name},
                    {"member", "function", "view-function", "mutable-view-function"});

    std::vector<SoaMemberId> members;
    std::vector<FunctionSchemaId> functions;
    std::vector<FunctionSchemaId> const_view_functions;
    std::vector<FunctionSchemaId> mutable_view_functions;
    for (auto const declaration : fields.declarations()) {
        auto const head{syntax_.head(declaration)};
        if (head == "member") {
            members.push_back(analyze_member(declarations, declaration));
        } else if (head == "function") {
            functions.push_back(analyze_function(declarations, declaration, true));
        } else if (head == "view-function") {
            const_view_functions.push_back(analyze_function(declarations, declaration));
        } else if (head == "mutable-view-function") {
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

auto SchemaAnalyzer::analyze_native_enum_helper(lispb::FormId const form) -> NativeEnumHelper {
    auto const value{syntax_.text(form, "native enum helper")};
    if (auto const parsed{try_parse_serialized_native_enum_helper(value)}) {
        return *parsed;
    }

    syntax_.fail(form, std::format("unknown native enum helper '{}'", value));
}

auto SchemaAnalyzer::analyze_relation(Declarations& declarations, lispb::FormId const form)
    -> SemanticRelationId {
    Fields const relation{syntax_, form, "relation", 2};
    relation.validate({P::unit});
    auto const unit{relation.optional(P::unit)};
    auto& records{declarations.semantic_relations};
    auto const record_id{records.append()};
    auto const record_index{records.index(record_id)};
    records.kind[record_index] = parse_keyword(syntax_,
                                               relation.positional(0),
                                               "semantic relationship kind",
                                               try_parse_serialized_semantic_relation_kind);
    records.target[record_index] = analyze_type_ref(declarations, relation.positional(1));
    records.unit[record_index] =
        !unit.has_value() ? std::nullopt : std::optional{analyze_semantic_relation_unit(*unit)};
    return record_id;
}

auto SchemaAnalyzer::analyze_semantic_relation_unit(lispb::FormId const form)
    -> SemanticRelationUnit {
    auto const value{syntax_.text(form, "semantic relationship unit")};
    if (auto const parsed{try_parse_serialized_semantic_relation_unit(value)}) {
        return *parsed;
    }

    syntax_.fail(form, "semantic relationship unit must be 'elements' or 'bytes'");
}

auto SchemaAnalyzer::analyze_packed_byte_order(lispb::FormId const form) -> PackedByteOrder {
    auto const value{syntax_.text(form, "packed byte order")};
    if (auto const parsed{try_parse_serialized_packed_byte_order(value)}) {
        return *parsed;
    }

    syntax_.fail(form, "packed byte order must be 'little' or 'big'");
}

auto SchemaAnalyzer::analyze_packed_bit_order(lispb::FormId const form) -> PackedBitOrder {
    auto const value{syntax_.text(form, "packed bit order")};
    if (auto const parsed{try_parse_serialized_packed_bit_order(value)}) {
        return *parsed;
    }

    syntax_.fail(form, "packed bit order must be 'lsb-first' or 'msb-first'");
}

auto SchemaAnalyzer::analyze_reserved(Declarations& declarations, lispb::FormId const form)
    -> ChildOccurrenceId {
    Fields const fields{syntax_, form, "reserved", 1};
    fields.validate({P::bits});
    auto& children{declarations.child_occurrences};
    auto const child{children.append()};
    children.kind[child] = ChildOccurrenceKind::reserved;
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
        if (!syntax_.is_list(form) || syntax_.head(form) != "projections") {
            continue;
        }

        if (seen) {
            syntax_.fail(form, "only one projections form is permitted");
        }
        seen = true;
        Fields const projections{syntax_, form, "projections", 0};
        projections.validate({}, {"cpp"});
        for (auto const projection : projections.declarations()) {
            if (result) {
                syntax_.fail(projection, "only one C++ projection is permitted");
            }

            Fields const cpp{syntax_, projection, "cpp", 0};
            cpp.validate({P::storage});
            result.emplace();
            if (auto const storage{cpp.optional(P::storage)}) {
                if (syntax_.text(*storage, "C++ storage") != "auto") {
                    result->storage = analyze_type_ref(declarations, *storage);
                }
            }
        }
    }

    return result;
}

auto SchemaAnalyzer::analyze_enumerator(Declarations& declarations, Fields const& value)
    -> EnumeratorId {
    value.validate({P::value, P::display_name, P::serialized_name, P::sentinel, P::groups});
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
    auto const has_underlying_type{syntax_.children(form).size() > 2 &&
                                   syntax_.kind(syntax_.children(form)[2]) !=
                                       lispb::TokenKind::attribute &&
                                   (!syntax_.is_list(syntax_.children(form)[2]) ||
                                    syntax_.head(syntax_.children(form)[2]) == "type-ref")};
    Fields const fields{syntax_, form, syntax_.head(form), has_underlying_type ? 2U : 1U};
    fields.validate({P::enum_array,
                     P::count,
                     P::native_api,
                     P::helpers,
                     P::bit_width,
                     P::ordering,
                     P::description,
                     P::contiguous_groups,
                     P::signed_},
                    {"value", "projections"});
    auto const cpp_projection{analyze_projections(declarations, fields)};
    for (auto const declaration : fields.declarations()) {
        if (syntax_.head(declaration) == "value") {
            Fields const value{syntax_, declaration, "value", 1};
            values.push_back(analyze_enumerator(declarations, value));
        }
    }

    std::vector<NativeEnumHelper> helpers;
    if (auto const list{fields.optional(P::helpers)}) {
        if (!syntax_.is_list(*list)) {
            syntax_.fail(*list, "helpers must be a list");
        }

        if (!boolean_or(fields, P::native_api)) {
            syntax_.fail(*list, "helpers requires :native-api true");
        }

        for (auto const& child : syntax_.children(*list)) {
            helpers.push_back(analyze_native_enum_helper(child));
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
            records.ordering[record_index] = EnumOrdering::priority;
            std::vector<StringId> groups;
            for (auto const group : syntax_.children(*ordering)) {
                groups.push_back(syntax_.identifier(group, "ordering group"));
            }

            records.group_order[record_index] = declarations.range(groups);
        } else {
            auto const mode{parse_keyword(
                syntax_, *ordering, "enum ordering", try_parse_serialized_enum_ordering)};
            if (mode == EnumOrdering::priority) {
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
    if (value == "pointer") {
        return false;
    }

    if (value == "reference") {
        return true;
    }

    syntax_.fail(form, std::format("expected 'pointer' or 'reference'; got '{}'", value));
}

auto SchemaAnalyzer::analyze_facade_access(lispb::Fields const& fields,
                                           SchemaProperty const key,
                                           cpp::Access const fallback) -> cpp::Access {
    auto const property{to_serialized_string(key)};
    auto const form{fields.optional(property)};
    if (!form) {
        return fallback;
    }

    auto const value{cpp::try_parse_serialized_access(syntax_.text(*form, property))};
    if (value) {
        return *value;
    }

    syntax_.fail(*form, "facade access must be public, protected or private");
}

auto SchemaAnalyzer::analyze_facade_method(Declarations& declarations,
                                           lispb::FormId const form,
                                           std::optional<cpp::Access> const access)
    -> FacadeMethodId {
    Fields const method{syntax_, form, "method", 2};
    method.validate({P::const_, P::noexcept_, P::target_name}, {"parameter"});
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

auto SchemaAnalyzer::analyze_facade_friend_kind(lispb::Fields const& fields) -> cpp::RecordKind {
    auto const form{fields.optional(P::friend_kind)};
    if (!form) {
        return cpp::RecordKind::class_;
    }

    auto const kind{
        parse_keyword(syntax_, *form, "friend kind", cpp::try_parse_serialized_record_kind)};
    if (kind == cpp::RecordKind::union_) {
        syntax_.fail(*form, "facade friend_kind must be class or struct");
    }

    return kind;
}

auto SchemaAnalyzer::analyze_facade(Declarations& declarations, lispb::FormId const form)
    -> DeclarationHandle {
    Fields const fields{syntax_, form, "facade", 3};
    fields.validate({P::validation,
                     P::validation_dependencies,
                     P::export_specifier,
                     P::bind_access,
                     P::method_access,
                     P::target_access,
                     P::friends,
                     P::friend_kind,
                     P::definitions_in_source,
                     P::target_storage},
                    {"method", "public", "protected", "private"});
    std::vector<FacadeMethodId> methods;
    for (auto const declaration : fields.declarations()) {
        auto const head{syntax_.head(declaration)};
        if (head == "method") {
            methods.push_back(analyze_facade_method(declarations, declaration));
            continue;
        }

        auto const access{cpp::try_parse_serialized_access(head).value()};
        Fields const group{syntax_, declaration, head, 0};
        group.validate({}, {"method"});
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
        analyze_facade_access(fields, P::bind_access, cpp::Access::public_);
    records.method_access[record_index] =
        analyze_facade_access(fields, P::method_access, cpp::Access::public_);
    records.target_access[record_index] =
        analyze_facade_access(fields, P::target_access, cpp::Access::private_);
    records.friends[record_index] = declarations.range(text_id_list_or(fields, P::friends));
    records.friend_kind[record_index] = analyze_facade_friend_kind(fields);
    records.definitions_in_source[record_index] = boolean_or(fields, P::definitions_in_source);
    records.reference_target[record_index] = reference_target;
    return record_id;
}

auto SchemaAnalyzer::analyze_setting_device(lispb::FormId const form) -> SettingDevice {
    auto const value{syntax_.text(form, "setting device")};
    if (auto const parsed{try_parse_serialized_setting_device(value)}) {
        return *parsed;
    }

    syntax_.fail(form, std::format("unknown setting device '{}'", value));
}

auto SchemaAnalyzer::analyze_control(Declarations& declarations, lispb::FormId const form)
    -> SettingControlId {
    Fields const fields{syntax_, form, "control", 1};
    fields.validate(
        {P::options_provider, P::availability_provider, P::min, P::max, P::step, P::custom_row});
    auto const kind{parse_keyword(syntax_,
                                  fields.positional(0),
                                  "setting control kind",
                                  try_parse_serialized_setting_control_kind)};
    auto optional_number = [&](SchemaProperty const key) -> std::optional<double> {
        auto const name{to_serialized_string(key)};
        auto const value{fields.optional(name)};
        if (!value) {
            return std::nullopt;
        }
        if (kind == SettingControlKind::integer_range) {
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
    Fields const fields{syntax_, form, "setting", 2};
    fields.validate({P::tooltip, P::category, P::device}, {"control"});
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
                                     ? analyze_setting_device(*fields.optional(P::device))
                                     : SettingDevice::shared;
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
    Fields const fields{syntax_, form, "member", 2};
    fields.validate({P::count,
                     P::enum_accessor,
                     P::bits,
                     P::tag,
                     P::case_,
                     P::default_,
                     P::initializer,
                     P::inline_members,
                     P::s7_exclude,
                     P::s7_default,
                     P::s7_name,
                     P::required,
                     P::nonzero,
                     P::positive,
                     P::nonnegative,
                     P::finite,
                     P::nonempty,
                     P::minimum,
                     P::maximum},
                    {"relation"});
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
    auto bound = [&](SchemaProperty key) -> S7Bound {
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
    Fields const fields{syntax_, form, "record", 1};
    fields.validate({P::layout,
                     P::bits,
                     P::invalid_value,
                     P::bit_order,
                     P::byte_order,
                     P::export_specifier,
                     P::constraint_policy,
                     P::comparison,
                     P::comparison_noexcept,
                     P::generate_member_names,
                     P::generate_s7_reader,
                     P::generate_s7_writer,
                     P::s7_writer_includes,
                     P::s7_tag,
                     P::s7_positional,
                     P::s7_constructor,
                     P::s7_reader_includes},
                    {"member", "group", "function", "reserved", "projections"});
    auto comparison{RecordComparison::none};
    if (auto const value{fields.optional(P::comparison)}) {
        comparison = parse_keyword(
            syntax_, *value, "record comparison", try_parse_serialized_record_comparison);
        if (comparison == RecordComparison::none) {
            syntax_.fail(*value, "expected equality or three-way");
        }
    }

    std::vector<FunctionSchemaId> functions;
    std::vector<ChildOccurrenceId> members;
    std::vector<RecordGroup> groups;
    members.reserve(fields.declarations().size());
    for (auto const declaration : fields.declarations()) {
        if (syntax_.head(declaration) == "function") {
            functions.push_back(analyze_function(declarations, declaration));
        } else if (syntax_.head(declaration) == "reserved") {
            members.push_back(analyze_reserved(declarations, declaration));
        } else if (syntax_.head(declaration) == "member") {
            members.push_back(analyze_record_member(declarations, declaration));
        } else if (syntax_.head(declaration) == "group") {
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
        records.layout[record_index] =
            parse_keyword(syntax_, *layout, "layout", try_parse_serialized_layout_kind);
    }

    if (auto const bits{fields.optional(P::bits)}) {
        records.bits[record_index] =
            static_cast<std::uint32_t>(bounded_integer(syntax_, *bits, "record bits", 1, 64));
    }

    if (auto const invalid{fields.optional(P::invalid_value)}) {
        records.invalid_value[record_index] = unsigned_integer(*invalid, "invalid value");
    }

    if (auto const order{fields.optional(P::bit_order)}) {
        records.bit_order[record_index] = analyze_packed_bit_order(*order);
    }

    if (auto const order{fields.optional(P::byte_order)}) {
        records.byte_order[record_index] = analyze_packed_byte_order(*order);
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
    Fields const fields{syntax_, form, "union", 1, true};
    fields.validate({P::layout, P::bits, P::export_specifier}, {"member", "case", "projections"});
    std::vector<ChildOccurrenceId> alternatives;
    for (auto const declaration : fields.declarations()) {
        if (syntax_.is_list(declaration) && syntax_.head(declaration) == "projections") {
            continue;
        }

        if (syntax_.is_list(declaration) && syntax_.head(declaration) == "member") {
            alternatives.push_back(analyze_record_member(declarations, declaration));
            continue;
        }

        auto& children{declarations.child_occurrences};
        auto const child{children.append()};
        if (syntax_.is_list(declaration)) {
            Fields const alternative{syntax_, declaration, "case", 2};
            alternative.validate({P::bits, P::count});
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
        records.layout[record_id] =
            parse_keyword(syntax_, *layout, "layout", try_parse_serialized_layout_kind);
    }

    if (auto const bits{fields.optional(P::bits)}) {
        records.bits[record_id] =
            static_cast<std::uint32_t>(bounded_integer(syntax_, *bits, "union bits", 1, 64));
    }

    return record_id;
}

auto SchemaAnalyzer::analyze_tagged_union(Declarations& declarations, FormId const form)
    -> DeclarationHandle {
    Fields const fields{syntax_, form, "tagged-union", 1};
    fields.validate({P::layout, P::bits, P::export_specifier}, {"tag", "case", "projections"});
    if (auto const layout{fields.optional(P::layout)};
        layout && syntax_.text(*layout, "tagged union layout") != "packed") {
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
        auto const head{syntax_.head(declaration)};
        if (head == "tag") {
            if (tag_form) {
                syntax_.fail(declaration, "tagged union has more than one tag");
            }
            tag_form = declaration;
            continue;
        }
        if (head != "case") {
            continue;
        }

        auto const forms{syntax_.children(declaration)};
        auto const has_payload{forms.size() > 2 &&
                               syntax_.kind(forms[2]) != lispb::TokenKind::attribute};
        Fields const alternative{syntax_, declaration, "case", has_payload ? 2U : 1U};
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
    Fields const fields{syntax_, form, "integer-scalar", 1};
    fields.validate({P::signed_, P::minimum, P::maximum, P::bit_width},
                    {"code", "relation", "projections"});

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
        if (syntax_.head(declaration) == "projections") {
            continue;
        }

        if (syntax_.head(declaration) == "relation") {
            if (relationship.has_value()) {
                syntax_.fail(declaration, "integer scalar may have only one relationship");
            }
            relationship = analyze_relation(declarations, declaration);
            continue;
        }

        Fields const code{syntax_, declaration, "code", 1};
        code.validate({P::value, P::sentinel});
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
    records.relationship[record_index] = relationship;
    records.cpp_projection[record_index] = analyze_projections(declarations, fields);
    return record_id;
}

auto SchemaAnalyzer::analyze_linear_quantized(Declarations& declarations, lispb::FormId const form)
    -> DeclarationHandle {
    Fields const fields{syntax_, form, "linear-quantized", 1};
    fields.validate({P::source, P::bits, P::reserved_codes, P::clipping}, {"projections"});

    auto clipping{QuantizationClipping::reject};
    if (auto const value{fields.optional(P::clipping)}) {
        auto const parsed{try_parse_serialized_quantization_clipping(
            syntax_.text(*value, "linear quantization clipping policy"))};
        if (!parsed) {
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
    Fields const fields{syntax_, form, "integer-varint", 1};
    fields.validate({P::source, P::encoding}, {"projections"});

    auto const encoding{parse_keyword(syntax_,
                                      fields.required(P::encoding),
                                      "integer varint encoding",
                                      try_parse_serialized_integer_varint_encoding)};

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
    Fields const fields{syntax_, form, "fixed-point", 1};
    fields.validate({P::total_bits, P::form, P::rounding}, {"projections"});

    auto const total_bits{
        bounded_integer(syntax_, fields.required(P::total_bits), "fixed-point total width", 1, 64)};
    auto const representation{fields.required(P::form)};
    auto const kind{try_parse_serialized_fixed_point_form(syntax_.head(representation))};
    if (!kind) {
        syntax_.fail(representation, "fixed-point form must be binary-point or range");
    }

    Fields const form_fields{syntax_, representation, to_serialized_string(*kind), 0};

    auto rounding{FixedPointRounding::nearest_even};
    if (auto const value{fields.optional(P::rounding)}) {
        auto const parsed{try_parse_serialized_fixed_point_rounding(
            syntax_.text(*value, "fixed-point rounding policy"))};
        if (!parsed) {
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
    if (*kind == FixedPointForm::binary_point) {
        form_fields.validate({P::signed_, P::fractional_bits}, {});
        records.signedness[record_index] =
            syntax_.evaluator().boolean(form_fields.required(P::signed_), "fixed-point signedness");
        records.fractional_bits[record_index] =
            static_cast<std::uint32_t>(bounded_integer(syntax_,
                                                       form_fields.required(P::fractional_bits),
                                                       "fixed-point fractional width",
                                                       0,
                                                       64));
    } else {
        form_fields.validate({P::minimum, P::maximum}, {});
        auto endpoint = [&](SchemaProperty key) -> double {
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
    Fields const fields{syntax_, form, "mini-float", 1};
    fields.validate({P::sign_bits, P::exponent_bits, P::significand_bits, P::bias},
                    {"projections"});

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
    Fields const fields{syntax_, form, "optional-sentinel", 1};
    fields.validate({P::source, P::sentinel}, {"projections"});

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
    Fields const fields{syntax_, form, "optional-presence-bit", 1};
    fields.validate({P::source}, {"projections"});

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
    auto const head{syntax_.head(form)};
    auto const kind{try_parse_serialized_declaration_kind(head)};
    if (kind) {
        switch (*kind) {
            case DeclarationKind::enumeration:
                return analyze_enum(declarations, form);
            case DeclarationKind::integer_scalar:
                return analyze_integer_scalar(declarations, form);
            case DeclarationKind::linear_quantized:
                return analyze_linear_quantized(declarations, form);
            case DeclarationKind::integer_varint:
                return analyze_integer_varint(declarations, form);
            case DeclarationKind::fixed_point:
                return analyze_fixed_point(declarations, form);
            case DeclarationKind::mini_float:
                return analyze_mini_float(declarations, form);
            case DeclarationKind::optional_sentinel:
                return analyze_optional_sentinel(declarations, form);
            case DeclarationKind::optional_presence_bit:
                return analyze_optional_presence_bit(declarations, form);
            case DeclarationKind::record:
                return analyze_record(declarations, form);
            case DeclarationKind::union_type:
                return analyze_union(declarations, form);
            case DeclarationKind::tagged_union:
                return analyze_tagged_union(declarations, form);
            case DeclarationKind::soa:
                return analyze_soa(declarations, form);
            case DeclarationKind::facade:
                return analyze_facade(declarations, form);
        }
    }

    syntax_.fail(form, std::format("unknown normal module declaration '{}'", head));
}

void SchemaAnalyzer::analyze_links(Declarations& declarations,
                                   FormId form,
                                   LinkedTables& links,
                                   std::vector<DeclarationHandle>& output) {
    auto const& syntax{syntax_};
    auto const args{syntax.children(form)};
    if (args.size() < 7) {
        syntax.fail(
            form, "expected linked-tables name, key, category field, index field, tables and keys");
    }
    auto const name{[&](FormId id) {
        static_cast<void>(syntax.identifier(id, "linked table identifier"));
        return std::string{syntax.text(id)};
    }};
    links.name = name(args[1]);
    links.key = analyze_type_ref(declarations, args[2]);
    links.category = name(args[3]);
    links.index = name(args[4]);
    for (auto clause : args.subspan(5)) {
        auto const parts{syntax.children(clause)};
        auto const head{syntax.head(clause)};
        if (head == "table" && (parts.size() == 4 || parts.size() == 6)) {
            auto const field{name(parts[1])};
            if (std::ranges::find(links.tables, field, &LinkedTable::name) != links.tables.end()) {
                syntax.fail(clause, "duplicate table");
            }
            auto const layout{syntax.text(parts[3])};
            if ((layout == "dense" || layout == "external" || layout == "blocked") &&
                parts.size() == 6) {
                auto policy{LinkedTable::Layout::Dense};
                if (layout == "external") {
                    policy = LinkedTable::Layout::External;
                } else if (layout == "blocked") {
                    policy = LinkedTable::Layout::Blocked;
                }
                links.tables.push_back({field,
                                        analyze_type_ref(declarations, parts[2]),
                                        analyze_type_ref(declarations, parts[4]),
                                        name(parts[5]),
                                        policy});
            } else if (layout == "indexed" && parts.size() == 4) {
                links.tables.push_back({field,
                                        analyze_type_ref(declarations, parts[2]),
                                        {},
                                        {},
                                        LinkedTable::Layout::Indexed});
            } else {
                syntax.fail(clause,
                            "expected dense, external or blocked with row type and reverse column, "
                            "or indexed");
            }
        } else if (head == "key" && parts.size() >= 3) {
            LinkedCategory category{name(parts[1]), {}};
            if (std::ranges::find(links.categories, category.name, &LinkedCategory::name) !=
                links.categories.end()) {
                syntax.fail(clause, "duplicate key category");
            }
            for (auto member : parts.subspan(2)) {
                auto const it{std::ranges::find(links.tables, name(member), &LinkedTable::name)};
                if (it == links.tables.end()) {
                    syntax.fail(member, "unknown linked table");
                }
                auto const index{static_cast<std::size_t>(it - links.tables.begin())};
                if (std::ranges::find(category.tables, index) != category.tables.end()) {
                    syntax.fail(member, "duplicate table membership");
                }
                category.tables.push_back(index);
            }
            auto& members{declarations.soa_members};
            std::vector<SoaMemberId> columns;
            auto column = [&](std::string const& field, TypeRefId type) {
                auto const id{members.append()};
                members.name[id] = declarations.strings().intern(field);
                members.kind[id] = SoaMemberKind::array;
                members.type[id] = type;
                columns.push_back(id);
            };
            for (auto index : category.tables) {
                auto const& table{links.tables[index]};
                if (table.layout == LinkedTable::Layout::External && !columns.empty()) {
                    syntax.fail(clause, "external storage must be the primary table");
                }
                if (table.layout == LinkedTable::Layout::Blocked && columns.empty()) {
                    syntax.fail(clause,
                                "blocked storage requires a primary dense or external table");
                }
                if (table.layout != LinkedTable::Layout::Indexed) {
                    column(table.name, table.row);
                }
            }
            if (columns.empty()) {
                column("keys", links.key);
            }
            auto& soas{declarations.soas};
            auto const lookup{soas.append()};
            soas.name[lookup] = declarations.strings().intern(category.name + "Lookup");
            soas.members[lookup] = declarations.range(columns);
            output.push_back(lookup);
            links.categories.push_back(std::move(category));
        } else {
            syntax.fail(clause, "expected (table name type layout) or (key category tables...)");
        }
    }
    if (links.categories.empty()) {
        syntax.fail(form, "missing key categories");
    }
}

auto SchemaAnalyzer::analyze_module(Declarations& declarations, lispb::FormId const form)
    -> ModuleHandle {
    auto const head{syntax_.head(form)};
    if (head == "schema") {
        Fields const fields{syntax_, form, head, 1};
        fields.validate({P::header,
                         P::source,
                         P::header_include,
                         P::namespace_,
                         P::prelude,
                         P::epilogue,
                         P::s7_constructors},
                        {"enum",
                         "integer-scalar",
                         "linear-quantized",
                         "integer-varint",
                         "fixed-point",
                         "mini-float",
                         "optional-sentinel",
                         "optional-presence-bit",
                         "record",
                         "union",
                         "tagged-union",
                         "struct",
                         "layout",
                         "linked-tables",
                         "facade"});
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
                if (syntax_.head(declaration) == "linked-tables") {
                    auto& links{modules.links[module_index]};
                    if (!links.name.empty()) {
                        syntax_.fail(declaration, "duplicate linked-tables declaration");
                    }
                    analyze_links(declarations, declaration, links, module_declarations);
                    continue;
                }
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

    if (head == "settings-module") {
        Fields const fields{syntax_, form, head, 1};
        fields.validate({P::header,
                         P::source,
                         P::header_include,
                         P::namespace_,
                         P::prelude,
                         P::storage,
                         P::export_specifier},
                        {"category", "setting"});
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
                if (syntax_.head(declaration) == "category") {
                    Fields const category{syntax_, declaration, "category", 2};
                    category.validate({});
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

    if (head == "umbrella-module") {
        Fields const fields{syntax_, form, head, 1};
        fields.validate(
            {P::header, P::source, P::header_include, P::namespace_, P::prelude, P::headers});
        auto& records{declarations.umbrella_modules};
        auto const record_id{records.append()};
        auto const record_index{records.index(record_id)};
        records.settings[record_index] = analyze_module_settings(declarations, fields);
        records.headers[record_index] =
            declarations.range(text_id_list(fields.required(P::headers), "umbrella headers"));
        return record_id;
    }

    syntax_.fail(form, std::format("unknown module declaration '{}'", head));
}

auto SchemaAnalyzer::analyze_external_integer(RegisteredTypes& registered, lispb::FormId const form)
    -> ExternalScalarId {
    auto& decls{registered.declarations};
    Fields const fields{syntax_, form, "integer", 0};
    fields.validate({P::signed_, P::bit_width, P::minimum, P::maximum}, {"code"});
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
        Fields const code{syntax_, declaration, "code", 1};
        code.validate({P::value, P::sentinel});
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
    Fields const fields{syntax_, form, "type", 1};
    fields.validate({P::spelling, P::header, P::pass_by}, {"integer", "floating-point"});
    ExternalScalarId semantics;
    auto& cpp_types{registry.cpp_types};
    auto const spelling{std::string{syntax_.text(fields.required(P::spelling), "type spelling")}};
    std::vector<cpp::TypeDependencyId> dependencies;
    if (auto const header{optional_text(fields, P::header)}) {
        dependencies.push_back(cpp_types.dependency(spelling, *header));
    }

    auto const type{cpp_types.add(spelling, dependencies)};
    if (auto const pass_by{fields.optional(P::pass_by)}) {
        cpp_types.set_parameter_passing(type,
                                        parse_keyword(syntax_,
                                                      *pass_by,
                                                      "parameter passing",
                                                      cpp::try_parse_serialized_parameter_passing));
    }

    for (auto const declaration : fields.declarations()) {
        if (semantics.kind() != ExternalScalarKind::none) {
            syntax_.fail(declaration, "type may have only one scalar description");
        }

        if (syntax_.head(declaration) == "integer") {
            semantics = analyze_external_integer(registry.registered, declaration);
        } else {
            Fields const float_fields{syntax_, declaration, "floating-point", 0};
            float_fields.validate({P::format});
            semantics = registry.registered.add_float_format(
                parse_keyword(syntax_,
                              float_fields.required(P::format),
                              "floating-point format",
                              try_parse_serialized_floating_point_format));
        }
    }

    return {syntax_.identifier(fields.positional(0), "type name"),
            registry.registered.append(type, semantics)};
}

}
