#include "semantic_analysis.h"

#include "semantic_columns.h"

#include <lispb/bit_width.h>
#include <lispb/diagnostics.h>
#include <lispb/enums.h>
#include <lispb/error_or.h>
#include <lispb/evaluator.h>
#include <lispb/exprs.h>
#include <lispb/fields.h>
#include <lispb/form_id.h>
#include <lispb/forms.h>
#include <lispb/indices.h>
#include <lispb/initializer.h>
#include <lispb/integer_scalars.h>
#include <lispb/language_keyword.h>
#include <lispb/module_lookups.h>
#include <lispb/packed_integer_value.h>
#include <lispb/records.h>
#include <lispb/semantic_range.h>
#include <lispb/soas.h>
#include <lispb/sources.h>
#include <lispb/strings.h>
#include <lispb/syntax_indices.h>
#include <lispb/tagged_unions.h>
#include <lispb/tokens.h>
#include <lispb/type_graph.h>
#include <lispb/type_id.h>

#include <algorithm>
#include <cassert>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <format>
#include <limits>
#include <optional>
#include <ranges>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace lispb {
using P = LanguageKeyword;

static auto type_kind(LanguageKeyword keyword) -> TypeKind {
    switch (keyword) {
        case P::FloatingPoint:
            return TypeKind::FloatingPoint;
        case P::Enum:
            return TypeKind::Enum;
        case P::IntegerScalar:
            return TypeKind::IntegerScalar;
        case P::Record:
        case P::PackedRecord:
            return TypeKind::Record;
        case P::Table:
            return TypeKind::Table;
        case P::TaggedUnion:
            return TypeKind::TaggedUnion;
        case P::EnumArray:
            return TypeKind::EnumArray;
        default:
            std::unreachable();
    }
}

auto SemanticAnalyzer::text_id(FormId form, std::string_view purpose) -> ErrorOr<StringId> {
    return forms.text_id(diagnostics, tokens, form, purpose);
}

auto SemanticAnalyzer::symbol(FormId form, std::string_view purpose) -> ErrorOr<StringId> {
    return forms.identifier(diagnostics, sources, tokens, form, purpose);
}

auto SemanticAnalyzer::keyword(FormId form, std::string_view purpose, Fields::Predicate allowed)
    -> ErrorOr<P> {
    return forms.keyword(diagnostics, sources, tokens, form, purpose, allowed);
}

auto SemanticAnalyzer::keywords(Fields const& fields, P key, Fields::Predicate allowed)
    -> ErrorOr<std::vector<P>> {
    using Result = ErrorOr<std::vector<P>>;

    std::vector<P> values;
    if (auto list{fields.optional(key)}) {
        auto const purpose{to_serialized_string(key)};
        if (list->kind() != FormKind::List) {
            return err<Result>(diagnostics.add<DiagnosticKind::MustBeAList>(
                forms.token_span(tokens, *list), purpose));
        }

        for (auto item : forms.children(*list)) {
            auto value{keyword(item, purpose, allowed)};
            RETURN_IF_ERROR(value);
            if (std::ranges::contains(values, *value)) {
                auto span{forms.token_span(tokens, item)};
                return err<Result>(
                    diagnostics.add<DiagnosticKind::HasAnInvalidOrDuplicateHelper>(span, purpose));
            }

            values.push_back(*value);
        }
    }

    return ok<Result>(std::move(values));
}

auto SemanticAnalyzer::width(FormId form, std::string_view purpose) -> ErrorOr<BitWidth> {
    using Result = ErrorOr<BitWidth>;

    auto value{evaluator.bounded_integer(form, purpose)};
    RETURN_IF_ERROR(value);
    if (*value < 1 || *value > 64) {
        return err<Result>(diagnostics.add<DiagnosticKind::MustBeInTheRangeGot>(
            forms.span(tokens, form), purpose, 1, 64, *value));
    }

    return ok<Result>(BitWidth::make(static_cast<std::uint8_t>(*value)));
}

auto SemanticAnalyzer::optional_type(Fields const& fields, P key) -> ErrorOr<TypeExpression> {
    using Result = ErrorOr<TypeExpression>;

    if (auto value{fields.optional(key)}) {
        return analyze_type_expression(*value);
    }
    return ok<Result>(TypeExpression{});
}

auto SemanticAnalyzer::read_fields(FormId form,
                                   LanguageKeyword head,
                                   std::size_t positionals,
                                   Fields::Predicate properties,
                                   Fields::Predicate children) -> ErrorOr<Fields> {
    return Fields::make(
        diagnostics, sources, tokens, forms, {form, head}, positionals, properties, children);
}

auto SemanticAnalyzer::optional_string(Fields const& fields, LanguageKeyword key, StringReader read)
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

auto SemanticAnalyzer::string_list(FormId form, std::string_view purpose, StringReader read)
    -> ErrorOr<std::vector<StringId>> {
    using Result = ErrorOr<std::vector<StringId>>;

    if (form.kind() != FormKind::List) {
        return err<Result>(
            diagnostics.add<DiagnosticKind::MustBeAList>(forms.token_span(tokens, form), purpose));
    }

    std::vector<StringId> result;
    result.reserve(forms.children(form).size());

    for (auto const child : forms.children(form)) {
        ASSIGN_OR_RETURN(result.emplace_back(), (this->*read)(child, purpose));
    }

    return ok<Result>(std::move(result));
}

auto SemanticAnalyzer::optional_list(Fields const& fields, LanguageKeyword key, StringReader read)
    -> ErrorOr<std::vector<StringId>> {
    using Result = ErrorOr<std::vector<StringId>>;

    if (auto const value{fields.optional(key)}) {
        return string_list(*value, to_serialized_string(key), read);
    }

    return ok<Result>();
}

auto SemanticAnalyzer::unsigned_integer(FormId const form, std::string_view const purpose)
    -> ErrorOr<std::uint64_t> {
    using Result = ErrorOr<std::uint64_t>;

    auto value_result{evaluator.integer(form, purpose)};
    RETURN_IF_ERROR(value_result);
    auto const value{*value_result};
    if (value.negative) {
        return err<Result>(diagnostics.add<DiagnosticKind::RequiresANonnegativeIntegerGot>(
            forms.span(tokens, form), purpose, value.magnitude));
    }

    return ok<Result>(value.magnitude);
}

auto SemanticAnalyzer::cpp_lines_or(Fields const& fields, LanguageKeyword const key)
    -> ErrorOr<std::vector<StringId>> {
    using Result = ErrorOr<std::vector<StringId>>;

    auto const value{fields.optional(key)};
    if (!value.has_value()) {
        return ok<Result>(std::vector<StringId>{});
    }

    if (value->kind() != FormKind::RawLiteral) {
        return string_list(*value, to_serialized_string(key), &SemanticAnalyzer::text_id);
    }

    if (tokens.keyword(forms.token(*value)) != LanguageKeyword::Cpp) {
        return err<Result>(diagnostics.add<DiagnosticKind::RequiresACppRawLiteralGot>(
            forms.token_span(tokens, *value),
            key,
            tokens.tag(sources.strings(), forms.token(*value))));
    }

    if (tokens.text(sources.strings(), forms.token(*value)).empty()) {
        return ok<Result>(std::vector<StringId>{});
    }

    return ok<Result>(std::vector<StringId>{tokens.text_id(forms.token(*value))});
}

auto SemanticAnalyzer::boolean_or(Fields const& fields,
                                  LanguageKeyword const key,
                                  bool const fallback) -> ErrorOr<bool> {
    using Result = ErrorOr<bool>;

    auto const value{fields.optional(key)};
    if (value) {
        return evaluator.boolean(*value, to_serialized_string(key));
    }

    return ok<Result>(fallback);
}

auto SemanticAnalyzer::analyze_type_expression(FormId const form) -> ErrorOr<TypeExpression> {
    using Result = ErrorOr<TypeExpression>;

    TypeExpression expression;
    auto name_form{form};

    if (form.kind() == FormKind::List) {
        if (forms.head_keyword(tokens, form) != P::TypeRef) {
            return err<Result>(diagnostics.add<DiagnosticKind::ExpectedForm>(
                forms.token_span(tokens, form), P::TypeRef));
        }

        auto fields_result{
            read_fields(form, LanguageKeyword::TypeRef, 1, is_schema_type_ref_properties)};
        RETURN_IF_ERROR(fields_result);
        auto const fields{std::move(*fields_result)};

        name_form = fields.positional(0);
        if (auto modifier{fields.optional(P::Form)}) {
            ASSIGN_OR_RETURN(expression.form, keyword(*modifier, "type modifier", is_type_form));
        }

        ASSIGN_OR_RETURN(expression.is_const, boolean_or(fields, P::Const));
    }

    auto const token{forms.token(name_form)};
    if (name_form.kind() != FormKind::Symbol) {
        return err<Result>(diagnostics.add<DiagnosticKind::UnknownLogicalTypeReference>(
            forms.token_span(tokens, name_form), tokens.text(sources.strings(), token)));
    }

    if (tokens.keyword(token) == P::Bool) {
        expression.type = TypeId{0, TypeKind::Boolean};
    } else {
        ASSIGN_OR_RETURN(expression.type, named_type(name_form, "type reference"));
    }

    return ok<Result>(expression);
}

auto SemanticAnalyzer::analyze_initializer(Fields const& fields) -> ErrorOr<Initializer> {
    using Result = ErrorOr<Initializer>;

    auto const form{fields.optional(P::Default)};
    if (!form) {
        return ok<Result>(Initializer{});
    }

    auto& values{graph.records.initializer_values};
    auto const add = [&](InitializerKind kind, auto& column, auto value) {
        auto const index{static_cast<std::uint32_t>(column.size())};
        column.push_back(value);

        return Initializer{kind, index};
    };

    if (form->kind() == FormKind::RawLiteral) {
        if (tokens.keyword(forms.token(*form)) != P::Cpp) {
            return err<Result>(diagnostics.add<DiagnosticKind::ExpectedAInitializer>(
                forms.token_span(tokens, *form), P::Cpp));
        }

        return ok<Result>(
            add(InitializerKind::target, values.texts, tokens.text_id(forms.token(*form))));
    }

    auto id_result{evaluator.evaluate(*form)};
    RETURN_IF_ERROR(id_result);
    auto const id{*id_result};

    switch (id.kind()) {
        case ValueKind::Integer:
            return ok<Result>(
                add(InitializerKind::integer, values.integers, evaluator.integer(id)));
        case ValueKind::Float32:
            return ok<Result>(
                add(InitializerKind::float32, values.float32_values, evaluator.float32(id)));
        case ValueKind::Float64:
            return ok<Result>(
                add(InitializerKind::float64, values.float64_values, evaluator.float64(id)));
        case ValueKind::Boolean:
            return ok<Result>(Initializer{InitializerKind::boolean,
                                          static_cast<std::uint32_t>(evaluator.boolean(id))});
        case ValueKind::Syntax:
            if (auto const quoted{evaluator.quoted(id)};
                quoted.kind() == FormKind::Symbol &&
                tokens.keyword(forms.token(quoted)) == P::Default) {
                return ok<Result>(Initializer{InitializerKind::type_default});
            }

            break;
        case ValueKind::String:
            break;
    }

    return err<Result>(diagnostics.add<DiagnosticKind::ExpectedAScalarInitializerOrCppExpression>(
        forms.token_span(tokens, *form)));
}

auto SemanticAnalyzer::analyze_column(FormId const form) -> DiagnosticId {
    using Result = DiagnosticId;

    auto fields{read_fields(form, LanguageKeyword::Column, 2, is_schema_soa_member_properties)};
    RETURN_IF_ERROR(fields);

    auto& soas{graph.soas};
    auto const column{soas.append_column()};

    ASSIGN_OR_RETURN(soas.column_name[column], symbol(fields->positional(0), "column name"));
    auto type_result{analyze_type_expression(fields->positional(1))};
    RETURN_IF_ERROR(type_result);
    soas.column_type.set(column, *type_result);

    if (auto const mapping{fields->optional(P::EquivalentMember)}) {
        ASSIGN_OR_RETURN(soas.column_equivalent_member[column],
                         symbol(*mapping, "equivalent-member"));
    }

    ASSIGN_OR_RETURN(soas.column_equivalent_accessor[column],
                     boolean_or(*fields, P::EquivalentAccessor));

    return {};
}

auto SemanticAnalyzer::analyze_soa(TypeId record_id, FormId const form) -> DiagnosticId {
    using Result = DiagnosticId;

    auto fields{read_fields(
        form, LanguageKeyword::Table, 1, is_schema_soa_properties, is_schema_soa_declarations)};
    RETURN_IF_ERROR(fields);

    auto& soas{graph.soas};
    auto const start{soas.column_name.size()};

    for (auto const [declaration, head] : fields->declarations()) {
        if (head == LanguageKeyword::Column) {
            RETURN_IF_ERROR(analyze_column(declaration));
        }
    }

    auto const row{record_id.index()};
    soas.member_ranges[row] = declaration_range(start, soas.column_name.size());

    auto equivalent_type_result{optional_type(*fields, P::EquivalentType)};
    RETURN_IF_ERROR(equivalent_type_result);
    soas.equivalent_type.set(row, *equivalent_type_result);

    return {};
}

auto SemanticAnalyzer::analyze_namespace(FormId form, StringId header_path) -> ErrorOr<StringId> {
    using Result = ErrorOr<StringId>;
    auto name{text_id(form, "namespace")};
    RETURN_IF_ERROR(name);
    if (!name->value) {
        return err<Result>(diagnostics.add<DiagnosticKind::MustNotBeEmpty>(
            forms.token_span(tokens, form),
            std::format("Module '{}' namespace", str(header_path))));
    }
    return name;
}

auto SemanticAnalyzer::analyze_header_options(Fields const& fields) -> ErrorOr<cpp::FileOptions> {
    using Result = ErrorOr<cpp::FileOptions>;

    cpp::FileOptions file_options;
    ASSIGN_OR_RETURN(file_options.header, text_id(fields.positional(0), "header path"));

    ASSIGN_OR_RETURN(file_options.prelude_lines, cpp_lines_or(fields, P::Prelude));
    ASSIGN_OR_RETURN(file_options.epilogue_lines, cpp_lines_or(fields, P::Epilogue));
    return ok<Result>(std::move(file_options));
}

auto SemanticAnalyzer::analyze_enumerator(TypeId owner, Fields const& value, std::size_t start)
    -> DiagnosticId {
    using Result = DiagnosticId;

    auto& enums{graph.enums};
    auto const id{enums.append_enumerator()};
    ASSIGN_OR_RETURN(enums.enumerator_name[id], symbol(value.positional(0), "enumerator name"));
    if (auto const operand{value.optional(P::Value)}) {
        ASSIGN_OR_RETURN(enums.enumerator_code[id], evaluator.integer(*operand, "enum value"));
    } else if (id > start) {
        auto const previous{enums.enumerator_code[id - 1]};
        if (previous.negative) {
            enums.enumerator_code[id] = SignedMagnitude::from_parts(true, previous.magnitude - 1);
        } else if (previous.magnitude == (std::numeric_limits<std::uint64_t>::max)()) {
            auto const kind{owner.kind() == TypeKind::TaggedUnion ? "Tagged union" : "Enum"};
            return diagnostics.add<DiagnosticKind::ImplicitEnumeratorOverflow>(
                forms.token_span(tokens, value.positional(0)),
                std::format("{} '{}'", kind, declaration_name(owner)),
                enums.enumerator_name[id]);
        } else {
            enums.enumerator_code[id] = SignedMagnitude{previous.magnitude + 1};
        }
    }

    auto read_name = [&](P key, StringId& destination) -> DiagnosticId {
        if (auto form{value.optional(key)}) {
            auto name{text_id(*form, to_serialized_string(key))};
            RETURN_IF_ERROR(name);
            if (!name->value) {
                return diagnostics.add<DiagnosticKind::MustNotBeEmpty>(
                    forms.token_span(tokens, *form),
                    std::format("Enum '{}' value '{}' {} name",
                                declaration_name(owner),
                                str(enums.enumerator_name[id]),
                                key == P::DisplayName ? "display" : "serialized"));
            }
            destination = *name;
        }
        return {};
    };

    RETURN_IF_ERROR(read_name(P::DisplayName, enums.enumerator_display_name[id]));
    RETURN_IF_ERROR(read_name(P::SerializedName, enums.enumerator_serialized_name[id]));

    auto identifier_list_or_result{optional_list(value, P::Groups, &SemanticAnalyzer::symbol)};
    RETURN_IF_ERROR(identifier_list_or_result);
    enums.enumerator_groups.set(id, *identifier_list_or_result);

    return {};
}

auto SemanticAnalyzer::analyze_enum_array(TypeId id, FormId const form) -> DiagnosticId {
    using Result = DiagnosticId;

    auto fields{read_fields(form, LanguageKeyword::EnumArray, 1, is_schema_enum_array_properties)};
    RETURN_IF_ERROR(fields);

    auto& arrays{graph.enum_arrays};

    auto const row{id.index()};
    auto required_result{fields->required(diagnostics, P::Index)};
    RETURN_IF_ERROR(required_result);
    auto index_type_result{analyze_type_expression(*required_result)};
    RETURN_IF_ERROR(index_type_result);
    arrays.index_type.set(row, *index_type_result);

    auto required_result2{fields->required(diagnostics, P::Value)};
    RETURN_IF_ERROR(required_result2);
    auto value_type_result{analyze_type_expression(*required_result2)};
    RETURN_IF_ERROR(value_type_result);
    arrays.value_type.set(row, *value_type_result);

    return {};
}

auto SemanticAnalyzer::analyze_enum(TypeId record_id,
                                    FormId const form,
                                    TypeId owner,
                                    std::size_t start) -> DiagnosticId {
    using Result = DiagnosticId;

    assert(record_id.kind() == TypeKind::Enum);
    auto const head{owner.kind() == TypeKind::TaggedUnion ? P::Tag : P::Enum};
    auto fields{read_fields(form,
                            head,
                            1,
                            is_schema_enum_properties,
                            head == P::Tag ? nullptr : is_schema_enum_declarations)};
    RETURN_IF_ERROR(fields);

    auto& enums{graph.enums};
    auto const row{record_id.index()};
    if (head == P::Tag) {
        assert(record_id.is_valid());
        assert(row < graph.names_[record_id.kind()].size());
        ASSIGN_OR_RETURN(graph.names_[record_id.kind()][row],
                         symbol(fields->positional(0), "enum name"));
    }

    for (auto const [declaration, keyword] : fields->declarations()) {
        auto value{read_fields(declaration, keyword, 1, is_schema_enumerator_properties)};
        RETURN_IF_ERROR(value);
        RETURN_IF_ERROR(analyze_enumerator(record_id, *value, start));
    }

    auto& description{enums.description[row]};
    ASSIGN_OR_RETURN(description, optional_string(*fields, P::Description));
    if (description) {
        auto const text{sources.strings().view(*description)};
        if (text.find_first_of("\r\n") != std::string_view::npos || text.ends_with('\\')) {
            return diagnostics.add<DiagnosticKind::EnumDescriptionMustFitOnOneCommentLine>(
                forms.token_span(tokens, fields->positional(0)));
        }
    }

    enums.value_ranges[row] = declaration_range(start, enums.enumerator_name.size());
    auto groups{optional_list(*fields, P::ContiguousGroups, &SemanticAnalyzer::symbol)};
    RETURN_IF_ERROR(groups);
    enums.contiguous_groups.set(row, *groups);

    std::optional<std::uint8_t> requested_width;
    if (auto value{fields->optional(P::BitWidth)}) {
        auto bits{width(*value, "enum bit width")};
        RETURN_IF_ERROR(bits);
        requested_width = bits->get();
    }

    ASSIGN_OR_RETURN(enums.enum_array[row], boolean_or(*fields, P::EnumArray));
    auto helpers_result{keywords(*fields, P::Helpers, is_schema_enum_helper)};
    RETURN_IF_ERROR(helpers_result);
    enums.helpers.set(row, *helpers_result);

    return resolve_enum(record_id, owner, requested_width);
}

auto SemanticAnalyzer::analyze_record_member(TypeId owner, FormId const form, bool packed)
    -> DiagnosticId {
    using Result = DiagnosticId;

    auto const packed_property = [](LanguageKeyword key) noexcept {
        return key != P::Default && is_schema_record_member_properties(key);
    };
    auto fields{read_fields(form,
                            LanguageKeyword::Member,
                            2,
                            packed ? +packed_property : is_schema_record_member_properties)};
    RETURN_IF_ERROR(fields);

    auto& records{graph.records};
    assert(records.member_name.size() < std::numeric_limits<std::uint32_t>::max());
    auto const member{static_cast<std::uint32_t>(records.member_name.size())};
    detail::append_defaults(records.member_name,
                            records.member_type,
                            records.member_accessor_key,
                            records.member_initializer);

    ASSIGN_OR_RETURN(records.member_name[member],
                     symbol(fields->positional(0), "record member name"));
    auto type_result{analyze_type_expression(fields->positional(1))};
    RETURN_IF_ERROR(type_result);
    records.member_type.set(member, *type_result);

    if (auto const key{fields->optional(P::EnumAccessor)}) {
        if (key->kind() != FormKind::List || forms.children(*key).size() != 2) {
            return diagnostics.add<DiagnosticKind::ExpectedEnumAccessorEnumEnumerator>(
                forms.token_span(tokens, *key));
        }

        auto const parts{forms.children(*key)};
        if (parts[0].kind() != FormKind::Symbol) {
            return diagnostics.add<DiagnosticKind::ExpectedALispbEnumReference>(
                forms.token_span(tokens, parts[0]));
        }

        auto enum_accessor_result{analyze_type_expression(parts[0])};
        RETURN_IF_ERROR(enum_accessor_result);
        auto& enumeration{graph.records.accessor_enum[owner.index()]};
        if (!packed || !type_result->plain() || type_result->type != TypeId{0, TypeKind::Boolean} ||
            (enumeration.is_valid() && enumeration != enum_accessor_result->type)) {
            return diagnostics.add<DiagnosticKind::UnknownProperty>(forms.token_span(tokens, *key),
                                                                    "enum-accessor");
        }
        enumeration = enum_accessor_result->type;
        ASSIGN_OR_RETURN(records.member_accessor_key[member],
                         symbol(parts[1], "accessor enumerator"));
    }

    if (!packed) {
        ASSIGN_OR_RETURN(records.member_initializer[member], analyze_initializer(*fields));
    }

    return {};
}

auto SemanticAnalyzer::analyze_record(TypeId record_id,
                                      FormId const form,
                                      LanguageKeyword const kind) -> DiagnosticId {
    using Result = DiagnosticId;

    auto fields{
        read_fields(form, kind, 1, is_schema_record_properties, is_schema_record_declarations)};
    RETURN_IF_ERROR(fields);

    auto comparison{LanguageKeyword::None};
    if (auto const value{fields->optional(P::Comparison)}) {
        ASSIGN_OR_RETURN(comparison, keyword(*value, "record comparison", is_schema_comparison));
        if (comparison == LanguageKeyword::None) {
            return diagnostics.add<DiagnosticKind::ExpectedEqualityOrThreeWay>(
                forms.token_span(tokens, *value));
        }
    }

    auto& records{graph.records};

    auto const row{record_id.index()};
    auto const packed{kind == LanguageKeyword::PackedRecord};
    records.packed[row] = packed;
    auto const start{records.member_name.size()};
    FormId constructor{};

    for (auto const [declaration, nested_head] : fields->declarations()) {
        if (nested_head == LanguageKeyword::Member) {
            RETURN_IF_ERROR(analyze_record_member(record_id, declaration, packed));
        } else if (nested_head == P::Constructor) {
            if (packed) {
                return diagnostics.add<DiagnosticKind::UnexpectedNestedDeclaration>(
                    forms.token_span(tokens, declaration), "constructor");
            }

            if (constructor.is_valid()) {
                return diagnostics.add<DiagnosticKind::DuplicateRecordConstructor>(
                    forms.token_span(tokens, declaration));
            }

            constructor = declaration;
        }
    }

    records.member_ranges[row] = declaration_range(start, records.member_name.size());
    if (!packed) {
        RETURN_IF_ERROR(analyze_constructor(record_id, constructor));
    }

    if (auto const invalid{fields->optional(P::InvalidValue)}) {
        ASSIGN_OR_RETURN(records.invalid_value[row], unsigned_integer(*invalid, "invalid value"));
    }

    records.comparison[row] = comparison;
    ASSIGN_OR_RETURN(records.generate_member_names[row],
                     boolean_or(*fields, P::GenerateMemberNames));

    return {};
}

auto SemanticAnalyzer::analyze_tagged_union(TypeId id, FormId const form) -> DiagnosticId {
    using Result = DiagnosticId;

    auto fields{read_fields(
        form, LanguageKeyword::TaggedUnion, 1, nullptr, is_schema_tagged_union_declarations)};
    RETURN_IF_ERROR(fields);

    auto& unions{graph.tagged_unions};

    std::optional<FormId> tag_form;
    auto const case_start{unions.case_types.size()};
    auto const start{graph.enums.enumerator_name.size()};

    for (auto const [declaration, head] : fields->declarations()) {
        if (head == LanguageKeyword::Tag) {
            if (tag_form) {
                return diagnostics.add<DiagnosticKind::TaggedUnionHasMoreThanOneTag>(
                    forms.token_span(tokens, declaration));
            }

            tag_form = declaration;
            continue;
        }

        auto const parts{forms.children(declaration)};
        auto const has_payload{parts.size() > 2 && !property_key(tokens, forms, parts[2])};
        auto alternative_result{read_fields(declaration,
                                            LanguageKeyword::Case,
                                            has_payload ? 2U : 1U,
                                            is_schema_enumerator_properties)};
        RETURN_IF_ERROR(alternative_result);
        auto const alternative{std::move(*alternative_result)};

        RETURN_IF_ERROR(analyze_enumerator(id, alternative, start));

        auto& payload{unions.case_types.emplace_back()};
        if (has_payload) {
            auto type{analyze_type_expression(alternative.positional(1))};
            RETURN_IF_ERROR(type);
            if (!type->plain()) {
                return diagnostics.add<DiagnosticKind::TaggedUnionPayloadHasNoFixedWidthEncoding>(
                    forms.token_span(tokens, alternative.positional(1)),
                    str(graph.enums.enumerator_name.back()),
                    declaration_name(id));
            }

            payload = type->type;
        }
    }

    if (!tag_form) {
        return diagnostics.add<DiagnosticKind::ExpectedForm>(forms.token_span(tokens, form),
                                                             P::Tag);
    }

    if (case_start == unions.case_types.size()) {
        return diagnostics.add<DiagnosticKind::TaggedUnionRequiresAtLeastOneCase>(
            forms.token_span(tokens, form));
    }

    auto const row{id.index()};
    auto const tag{unions.tags[row]};
    RETURN_IF_ERROR(analyze_enum(tag, *tag_form, id, start));
    unions.case_ranges[row] = declaration_range(case_start, unions.case_types.size());

    return {};
}

auto SemanticAnalyzer::read_integer_domain(FormId form, Fields const& fields, TypeId type)
    -> DiagnosticId {
    using Result = DiagnosticId;

    auto const span{forms.token_span(tokens, form)};
    auto const ctx{"Integer scalar"};
    std::optional<BitWidth> bit_width;
    auto const width_form{fields.optional(P::BitWidth)};
    auto const sign{fields.optional(P::Signed)};

    if (width_form) {
        ASSIGN_OR_RETURN(bit_width, width(*width_form, "integer scalar bit width"));
    }

    bool signedness{};
    if (sign) {
        ASSIGN_OR_RETURN(signedness, evaluator.boolean(*sign, to_serialized_string(P::Signed)));
    }

    auto const lower{fields.optional(P::Minimum)};
    auto const upper{fields.optional(P::Maximum)};
    if (!bit_width && (!lower || !upper)) {
        return diagnostics
            .add<DiagnosticKind::IntegerScalarRequiresBitWidthOrBothMinimumAndMaximum>(span);
    }

    auto [minimum_value,
          maximum_value]{integer_range(bit_width ? bit_width->get() : 64U, signedness)};
    if (lower) {
        ASSIGN_OR_RETURN(minimum_value, evaluator.integer(*lower, "integer minimum"));
    }

    if (upper) {
        ASSIGN_OR_RETURN(maximum_value, evaluator.integer(*upper, "integer maximum"));
    }

    std::vector<NamedCode> named_codes;

    if (maximum_value < minimum_value) {
        return diagnostics.add<DiagnosticKind::MinimumExceedsMaximum>(span, ctx);
    }

    if (!signedness && minimum_value.negative) {
        return diagnostics.add<DiagnosticKind::UnsignedDomainContainsANegativeValue>(span, ctx);
    }

    auto required_minimum{minimum_value};
    auto required_maximum{maximum_value};
    std::set<StringId> code_names;
    std::set<PackedIntegerValue> code_values;

    for (auto const child : fields.declarations()) {
        auto item{read_fields(child.form, P::Code, 1, is_schema_integer_code_properties)};
        RETURN_IF_ERROR(item);

        NamedCode code{};
        ASSIGN_OR_RETURN(code.name, symbol(item->positional(0), "integer code name"));

        auto operand{item->required(diagnostics, P::Value)};
        RETURN_IF_ERROR(operand);
        ASSIGN_OR_RETURN(code.value, evaluator.integer(*operand, "integer code value"));
        named_codes.push_back(code);

        auto const [name, value]{code};
        auto const code_context{std::format("{} code '{}'", ctx, sources.strings().view(name))};

        if (!code_names.insert(name).second) {
            return diagnostics.add<DiagnosticKind::HasDuplicateCode>(
                span, ctx, sources.strings().view(name));
        }

        if (!code_values.insert(value).second) {
            return diagnostics.add<DiagnosticKind::HasDuplicateCodeValue>(span, ctx, value);
        }

        if (!signedness && value.negative) {
            return diagnostics.add<DiagnosticKind::IsNegativeInAnUnsignedDomain>(span,
                                                                                 code_context);
        }

        required_minimum = std::min(required_minimum, value);
        required_maximum = std::max(required_maximum, value);
    }

    auto const minimum_bits{
        minimum_packed_integer_bits(required_minimum, required_maximum, signedness)};
    if (!minimum_bits.has_value()) {
        return diagnostics.add<DiagnosticKind::DomainDoesNotFitTheSupported164BitRange>(span, ctx);
    }

    if (bit_width.has_value() && *bit_width < *minimum_bits) {
        return diagnostics.add<DiagnosticKind::BitWidthIsSmallerThanTheRequiredBits>(
            span, ctx, bit_width->get(), *minimum_bits);
    }

    auto const effective{bit_width.value_or(BitWidth::make(*minimum_bits))};
    auto const range{integer_range(effective.get(), signedness)};
    auto start{minimum_value};
    auto end{maximum_value};

    for (auto value : code_values) {
        if (consecutive(end, value)) {
            end = value;
        }
    }

    for (auto value : code_values | std::views::reverse) {
        if (consecutive(value, start)) {
            start = value;
        }
    }

    assert(type.is_valid());
    assert(type.index() < graph.bit_widths_[type.kind()].size());
    graph.bit_widths_[type.kind()][type.index()] = effective.get();

    auto& domains{graph.integer_scalars};
    domains.minimum_value.push_back(minimum_value);
    domains.maximum_value.push_back(maximum_value);
    domains.signedness.push_back(signedness);
    domains.named_codes.emplace_back();
    domains.named_codes.set(type.index(), named_codes);
    domains.covers_encoding.push_back(range.min == start && range.max == end);

    return {};
}

auto SemanticAnalyzer::analyze_integer_scalar(TypeId record_id, FormId const form) -> DiagnosticId {
    using Result = DiagnosticId;

    auto fields{read_fields(form,
                            LanguageKeyword::IntegerScalar,
                            1,
                            is_schema_integer_scalar_properties,
                            is_schema_integer_scalar_declarations)};
    RETURN_IF_ERROR(fields);

    RETURN_IF_ERROR(read_integer_domain(form, *fields, record_id));
    return {};
}

auto SemanticAnalyzer::analyze_declaration(TypeId type, ClassifiedForm item) -> DiagnosticId {
    using Result = DiagnosticId;

    auto const [form, kind]{item};

    switch (kind) {
        default:
            std::unreachable();
        case LanguageKeyword::Enum:
            return analyze_enum(type, form, type, graph.enums.enumerator_name.size());
        case LanguageKeyword::EnumArray:
            return analyze_enum_array(type, form);
        case LanguageKeyword::FloatingPoint: {
            auto fields{read_fields(form, kind, 1, is_float_properties)};
            RETURN_IF_ERROR(fields);
            auto format{fields->required(diagnostics, P::Format)};
            RETURN_IF_ERROR(format);
            ASSIGN_OR_RETURN(graph.float_formats[type.index()],
                             keyword(*format, "floating-point format", is_schema_float_format));
            return {};
        }
        case LanguageKeyword::IntegerScalar:
            return analyze_integer_scalar(type, form);
        case LanguageKeyword::Record:
        case LanguageKeyword::PackedRecord:
            return analyze_record(type, form, kind);
        case LanguageKeyword::TaggedUnion:
            return analyze_tagged_union(type, form);
        case LanguageKeyword::Table:
            return analyze_soa(type, form);
    }
}

auto SemanticAnalyzer::bind_definitions(std::span<FormSpan const> root_form_spans,
                                        ModuleLookups& bindings) -> DiagnosticId {
    using Result = DiagnosticId;

    assert(&bindings == &module_lookups);

    auto const module_count{root_form_spans.size()};
    for (std::uint32_t module_index{}; module_index < module_count; ++module_index) {
        ModuleId const owner_module{module_index};
        for (auto form : forms.ids(root_form_spans[module_index])) {
            if (forms.head_keyword(tokens, form) != P::Definition) {
                continue;
            }

            auto const children{forms.children(form)};
            if (children.size() != 3 || children[1].kind() != FormKind::Symbol) {
                return diagnostics.add<DiagnosticKind::InvalidBindingDeclaration>(
                    forms.token_span(tokens, form));
            }

            auto name{symbol(children[1], "binding")};
            RETURN_IF_ERROR(name);

            auto const row{static_cast<std::uint32_t>(bindings.declaration_forms.size())};
            RETURN_IF_ERROR(bindings.bind(
                diagnostics, tokens, forms, owner_module, *name, form, P::Definition, row));
        }
    }

    return {};
}

auto SemanticAnalyzer::bind_module(ModuleId owner_module,
                                   std::span<FormId const> expanded_ids,
                                   ModuleLookups& bindings) -> DiagnosticId {
    using Result = DiagnosticId;

    assert(&bindings == &module_lookups);

    for (auto form : expanded_ids) {
        auto const word{forms.head_keyword(tokens, form)};
        if (word == P::Definition) {
            continue;
        }

        if (!word || !is_declaration_form(*word) || forms.children(form).size() < 2) {
            return diagnostics.add<DiagnosticKind::UnknownTopLevelLispbDeclaration>(
                forms.token_span(tokens, form), forms.head(sources.strings(), tokens, form));
        }

        if (!is_type_declaration(*word)) {
            continue;
        }

        auto name{symbol(forms.child(form, 1), "declaration name")};
        RETURN_IF_ERROR(name);

        auto const tag{*word == P::TaggedUnion ? graph.register_type(TypeKind::Enum) : TypeId{}};
        auto const type{graph.register_type(type_kind(*word))};
        if (tag.is_valid()) {
            graph.tagged_unions.tags[type.index()] = tag;
        }

        RETURN_IF_ERROR(bindings.bind(
            diagnostics, tokens, forms, owner_module, *name, form, *word, type.index()));
    }

    return {};
}

auto SemanticAnalyzer::named_type(FormId form, std::string_view purpose) -> ErrorOr<TypeId> {
    using Result = ErrorOr<TypeId>;

    auto name{symbol(form, purpose)};
    RETURN_IF_ERROR(name);
    auto const row{module_lookups.lookup(tokens, module, *name)};
    if (!row || !is_type_declaration(module_lookups.declaration_kinds[*row])) {
        return err<Result>(diagnostics.add<DiagnosticKind::UnknownLogicalTypeReference>(
            forms.token_span(tokens, form), sources.strings().view(*name)));
    }

    return ok<Result>(module_lookups.kind_payload_indices[*row],
                      type_kind(module_lookups.declaration_kinds[*row]));
}

auto SemanticAnalyzer::claim_cpp_export(FormId form) -> ErrorOr<TypeId> {
    using Result = ErrorOr<TypeId>;
    auto type{named_type(form, "exported type")};
    RETURN_IF_ERROR(type);
    if (!assigned.insert(*type).second) {
        return err<Result>(diagnostics.add<DiagnosticKind::DuplicateExport>(
            forms.token_span(tokens, form), "C++", str(graph.name(*type))));
    }
    return type;
}

auto SemanticAnalyzer::analyze_map(FormId form) -> DiagnosticId {
    using Result = DiagnosticId;

    auto fields{read_fields(form, P::Map, 2, is_cpp_map_properties)};
    RETURN_IF_ERROR(fields);

    auto id{claim_cpp_export(fields->positional(0))};
    RETURN_IF_ERROR(id);

    auto spelling{forms.text(diagnostics, sources, tokens, fields->positional(1), "C++ spelling")};
    RETURN_IF_ERROR(spelling);
    auto header{optional_string(*fields, P::Header)};
    RETURN_IF_ERROR(header);
    if (spelling->empty() || (*header && sources.strings().view(**header).empty())) {
        return diagnostics.add<DiagnosticKind::InvalidExport>(
            forms.token_span(tokens, form), "C++", sources.strings().view(graph.name(*id)));
    }

    requests.mappings.emplace(*id,
                              cpp::Mapping{sources.strings().intern(*spelling),
                                           header->value_or(StringId{}),
                                           forms.token_span(tokens, form)});
    return {};
}

auto SemanticAnalyzer::analyze_header(FormId form) -> ErrorOr<cpp::HeaderRequest> {
    using Result = ErrorOr<cpp::HeaderRequest>;

    auto fields{
        read_fields(form, P::Header, 1, is_cpp_header_properties, is_cpp_header_declarations)};
    RETURN_IF_ERROR(fields);
    auto settings{analyze_header_options(*fields)};
    RETURN_IF_ERROR(settings);

    auto names{fields->references()};
    auto const spaces{fields->declarations()};
    if (!spaces.empty()) {
        auto const body{forms.children(spaces.front().form)};

        if (!names.empty() || spaces.size() != 1 || body.size() < 3) {
            return err<Result>(diagnostics.add<DiagnosticKind::InvalidExport>(
                forms.token_span(tokens, form), "C++", "namespace"));
        }

        ASSIGN_OR_RETURN(settings->namespace_name, analyze_namespace(body[1], settings->header));
        names = body.subspan(2);
    }

    if (names.empty() || sources.strings().view(settings->header).empty()) {
        return err<Result>(diagnostics.add<DiagnosticKind::InvalidExport>(
            forms.token_span(tokens, form), "C++", "header"));
    }

    std::vector<TypeId> members;

    for (auto name : names) {
        auto binding{claim_cpp_export(name)};
        RETURN_IF_ERROR(binding);
        auto const type{*binding};
        if (type.kind() == TypeKind::FloatingPoint) {
            return err<Result>(diagnostics.add<DiagnosticKind::InvalidExport>(
                forms.token_span(tokens, name), "C++", sources.strings().view(graph.name(type))));
        }

        if (type.kind() == TypeKind::TaggedUnion) {
            members.push_back(graph.tagged_unions.tags[type.index()]);
        }
        members.push_back(type);
    }

    return ok<Result>(std::move(*settings), std::move(members));
}

auto SemanticAnalyzer::analyze(std::span<FormSpan const> root_form_spans,
                               S7Exports& exports,
                               Exprs& exprs) -> DiagnosticId {
    using Result = DiagnosticId;

    assert(!graph.names_[TypeKind::Boolean].empty());
    assert(!graph.names_[TypeKind::Macro].empty());
    assert(!graph.names_[TypeKind::ExportCpp].empty());
    assert(!graph.names_[TypeKind::ExportS7].empty());
    graph.names_[TypeKind::Boolean][0] = sources.strings().intern("bool");
    graph.names_[TypeKind::Macro][0] = sources.strings().intern("macro");
    graph.names_[TypeKind::ExportCpp][0] = sources.strings().intern("export-cpp");
    graph.names_[TypeKind::ExportS7][0] = sources.strings().intern("export-s7");

    auto const count{module_lookups.declaration_kinds.size()};
    for (std::size_t row{}; row < count; ++row) {
        auto const word{module_lookups.declaration_kinds[row]};
        if (!is_type_declaration(word)) {
            continue;
        }

        TypeId const type{module_lookups.kind_payload_indices[row], type_kind(word)};
        module = module_lookups.owner_modules[row];
        assert(type.is_valid());
        assert(type.index() < graph.names_[type.kind()].size());
        graph.names_[type.kind()][type.index()] = module_lookups.names[row];
        RETURN_IF_ERROR(analyze_declaration(type, {module_lookups.declaration_forms[row], word}));
    }

    RETURN_IF_ERROR(finalize());

    auto const module_count{root_form_spans.size()};
    for (std::uint32_t module_index{}; module_index < module_count; ++module_index) {
        module = ModuleId{module_index};
        for (auto form : forms.ids(root_form_spans[module_index])) {
            auto const word{forms.head_keyword(tokens, form)};
            if (word == P::ExportS7) {
                RETURN_IF_ERROR(analyze_s7(form, exports));
                exprs.add_export_s7(form);
            } else if (word == P::ExportCpp) {
                auto fields{read_fields(form, P::ExportCpp, 0, nullptr, is_cpp_exports)};
                RETURN_IF_ERROR(fields);

                for (auto const& child : fields->declarations()) {
                    if (child.keyword == P::Map) {
                        RETURN_IF_ERROR(analyze_map(child.form));
                    } else if (child.keyword == P::Post) {
                        auto post{read_fields(child.form, P::Post, 2)};
                        RETURN_IF_ERROR(post);
                        auto target{named_type(post->positional(0), "exported type")};
                        RETURN_IF_ERROR(target);
                        if (target->kind() != TypeKind::Record &&
                            target->kind() != TypeKind::IntegerScalar &&
                            target->kind() != TypeKind::TaggedUnion) {
                            return diagnostics.add<DiagnosticKind::InvalidExport>(
                                forms.token_span(tokens, child.form),
                                "C++",
                                sources.strings().view(graph.name(*target)));
                        }

                        auto const fragment{post->positional(1)};
                        auto const token{forms.token(fragment)};
                        if (fragment.kind() != FormKind::RawLiteral ||
                            tokens.keyword(token) != P::Cpp) {
                            return diagnostics.add<DiagnosticKind::RequiresACppRawLiteralGot>(
                                forms.token_span(tokens, fragment),
                                P::Post,
                                tokens.tag(sources.strings(), token));
                        }

                        requests.post_targets.push_back(*target);
                        requests.post_fragments.push_back(tokens.text_id(token));
                    } else {
                        ASSIGN_OR_RETURN(requests.headers.emplace_back(),
                                         analyze_header(child.form));
                    }
                }

                exprs.add_export_cpp(form);
            }
        }
    }

    return {};
}

}
