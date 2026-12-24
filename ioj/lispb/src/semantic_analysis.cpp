#include "semantic_analysis.h"

#include "interpreter.h"
#include "semantic_columns.h"

#include <lispb/diagnostics.h>
#include <lispb/enums.h>
#include <lispb/error_or.h>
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
            return TypeKind::FloatingPointScalar;
        case P::Enum:
            return TypeKind::Enumeration;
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
    return forms_.text_id(diagnostics_, tokens_, form, purpose);
}

auto SemanticAnalyzer::symbol(FormId form, std::string_view purpose) -> ErrorOr<StringId> {
    return forms_.identifier(diagnostics_, sources_, tokens_, form, purpose);
}

auto SemanticAnalyzer::keyword(FormId form, std::string_view purpose, Fields::Predicate allowed)
    -> ErrorOr<P> {
    using Result = ErrorOr<P>;

    auto spelling{text_id(form, purpose)};
    RETURN_IF_ERROR(spelling);
    if (auto const value{tokens_.keyword(forms_.token(form))}; value && allowed(*value)) {
        return ok<Result>(*value);
    }

    return err<Result>(diagnostics_.add<DiagnosticKind::UnknownKeyword>(
        forms_.token_span(tokens_, form), purpose, sources_.strings().view(*spelling)));
}

auto SemanticAnalyzer::keywords(Fields const& fields, P key, Fields::Predicate allowed)
    -> ErrorOr<std::vector<P>> {
    using Result = ErrorOr<std::vector<P>>;

    std::vector<P> values;
    if (auto list{fields.optional(key)}) {
        auto const purpose{to_serialized_string(key)};
        if (list->kind() != FormKind::List) {
            return err<Result>(diagnostics_.add<DiagnosticKind::MustBeAList>(
                forms_.token_span(tokens_, *list), purpose));
        }

        for (auto item : forms_.children(*list)) {
            auto value{keyword(item, purpose, allowed)};
            RETURN_IF_ERROR(value);
            if (std::ranges::contains(values, *value)) {
                auto span{forms_.token_span(tokens_, item)};
                return err<Result>(
                    diagnostics_.add<DiagnosticKind::HasAnInvalidOrDuplicateHelper>(span, purpose));
            }

            values.push_back(*value);
        }
    }

    return ok<Result>(std::move(values));
}

auto SemanticAnalyzer::width(FormId form, std::string_view purpose) -> ErrorOr<BitWidth> {
    using Result = ErrorOr<BitWidth>;

    auto value{interpreter_.bounded_integer(form, purpose)};
    RETURN_IF_ERROR(value);
    if (*value < 1 || *value > 64) {
        return err<Result>(diagnostics_.add<DiagnosticKind::MustBeInTheRangeGot>(
            forms_.span(tokens_, form), purpose, 1, 64, *value));
    }

    return ok<Result>(BitWidth{static_cast<std::uint8_t>(*value)});
}

auto SemanticAnalyzer::read_fields(FormId form,
                                   LanguageKeyword head,
                                   std::size_t positionals,
                                   Fields::Predicate properties,
                                   Fields::Predicate children) -> ErrorOr<Fields> {
    return Fields::make(
        diagnostics_, sources_, tokens_, forms_, {form, head}, positionals, properties, children);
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
        return err<Result>(diagnostics_.add<DiagnosticKind::MustBeAList>(
            forms_.token_span(tokens_, form), purpose));
    }

    std::vector<StringId> result;
    result.reserve(forms_.children(form).size());

    for (auto const child : forms_.children(form)) {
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

    auto value_result{interpreter_.integer(form, purpose)};
    RETURN_IF_ERROR(value_result);
    auto const value{*value_result};
    if (value.negative) {
        return err<Result>(diagnostics_.add<DiagnosticKind::RequiresANonnegativeIntegerGot>(
            forms_.span(tokens_, form), purpose, value.magnitude));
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

    auto const token{forms_.token(*value)};
    if (tokens_.keyword(token) != LanguageKeyword::Cpp) {
        return err<Result>(diagnostics_.add<DiagnosticKind::RequiresACppRawLiteralGot>(
            forms_.token_span(tokens_, *value), key, tokens_.tag(sources_.strings(), token)));
    }

    auto const text{tokens_.text_id(token)};
    if (text == StringId{}) {
        return ok<Result>(std::vector<StringId>{});
    }

    return ok<Result>(std::vector<StringId>{text});
}

auto SemanticAnalyzer::boolean_or(Fields const& fields,
                                  LanguageKeyword const key,
                                  bool const fallback) -> ErrorOr<bool> {
    using Result = ErrorOr<bool>;

    auto const value{fields.optional(key)};
    if (value) {
        return interpreter_.boolean(*value, to_serialized_string(key));
    }

    return ok<Result>(fallback);
}

auto SemanticAnalyzer::analyze_initializer(Fields const& fields) -> ErrorOr<Initializer> {
    using Result = ErrorOr<Initializer>;

    auto const form{fields.optional(P::Default)};
    if (!form) {
        return ok<Result>(Initializer{});
    }

    auto& values{graph_.records_.initializer_values};
    auto const add = [&](InitializerKind kind, auto& column, auto value) {
        auto const index{static_cast<std::uint32_t>(column.size())};
        column.push_back(value);

        return Initializer{kind, index};
    };

    if (form->kind() == FormKind::RawLiteral) {
        auto const token{forms_.token(*form)};
        if (tokens_.keyword(token) != P::Cpp) {
            return err<Result>(diagnostics_.add<DiagnosticKind::ExpectedAInitializer>(
                forms_.token_span(tokens_, *form), P::Cpp));
        }

        return ok<Result>(add(InitializerKind::target, values.texts, tokens_.text_id(token)));
    }

    auto id_result{interpreter_.eval(*form)};
    RETURN_IF_ERROR(id_result);
    auto const id{*id_result};

    switch (id.kind()) {
        case ValueKind::Integer:
            return ok<Result>(
                add(InitializerKind::integer, values.integers, interpreter_.integer(id)));
        case ValueKind::Float32:
            return ok<Result>(
                add(InitializerKind::float32, values.float32_values, interpreter_.float32(id)));
        case ValueKind::Float64:
            return ok<Result>(
                add(InitializerKind::float64, values.float64_values, interpreter_.float64(id)));
        case ValueKind::Boolean:
            return ok<Result>(Initializer{InitializerKind::boolean,
                                          static_cast<std::uint32_t>(interpreter_.boolean(id))});
        case ValueKind::Syntax:
            if (auto const quoted{interpreter_.quoted(id)};
                quoted.kind() == FormKind::Symbol &&
                tokens_.keyword(forms_.token(quoted)) == P::Default) {
                return ok<Result>(Initializer{InitializerKind::type_default});
            }

            break;
        case ValueKind::String:
            break;
    }

    return err<Result>(diagnostics_.add<DiagnosticKind::ExpectedAScalarInitializerOrCppExpression>(
        forms_.token_span(tokens_, *form)));
}

auto SemanticAnalyzer::analyze_column(FormId const form) -> DiagnosticId {
    using Result = DiagnosticId;

    auto fields{read_fields(form, LanguageKeyword::Column, 2, is_schema_soa_member_properties)};
    RETURN_IF_ERROR(fields);

    auto name{symbol(fields->positional(0), "column name")};
    RETURN_IF_ERROR(name);
    auto type{named_type(fields->positional(1))};
    RETURN_IF_ERROR(type);

    auto& soas{graph_.soas_};
    auto const column{soas.append_column(*type)};
    soas.column_name[column] = *name;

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

    auto& soas{graph_.soas_};
    auto const start{soas.column_name.size()};

    for (auto const [declaration, head] : fields->declarations()) {
        if (head == LanguageKeyword::Column) {
            RETURN_IF_ERROR(analyze_column(declaration));
        }
    }

    auto const row{record_id.table().value()};
    soas.member_ranges[row] = declaration_range(start, soas.column_name.size());

    if (auto const equivalent{fields->optional(P::EquivalentType)}) {
        ASSIGN_OR_RETURN(soas.equivalent_type[row], named_type(*equivalent));
    }

    return {};
}

auto SemanticAnalyzer::analyze_namespace(FormId form, StringId header_path) -> ErrorOr<StringId> {
    using Result = ErrorOr<StringId>;
    auto name{text_id(form, "namespace")};
    RETURN_IF_ERROR(name);
    if (!name->value) {
        return err<Result>(diagnostics_.add<DiagnosticKind::MustNotBeEmpty>(
            forms_.token_span(tokens_, form),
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

    auto& enums{graph_.enums_};
    auto const id{enums.append_enumerator()};
    ASSIGN_OR_RETURN(enums.enumerator_name[id], symbol(value.positional(0), "enumerator name"));
    if (auto const operand{value.optional(P::Value)}) {
        ASSIGN_OR_RETURN(enums.enumerator_code[id], interpreter_.integer(*operand, "enum value"));
    } else if (id > start) {
        auto const previous{enums.enumerator_code[id - 1]};
        if (previous.negative) {
            enums.enumerator_code[id] = SignedMagnitude::from_parts(true, previous.magnitude - 1);
        } else if (previous.magnitude == (std::numeric_limits<std::uint64_t>::max)()) {
            auto const kind{owner.kind() == TypeKind::TaggedUnion ? "Tagged union" : "Enum"};
            return diagnostics_.add<DiagnosticKind::ImplicitEnumeratorOverflow>(
                forms_.token_span(tokens_, value.positional(0)),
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
                return diagnostics_.add<DiagnosticKind::MustNotBeEmpty>(
                    forms_.token_span(tokens_, *form),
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

auto SemanticAnalyzer::analyze_enum_array(FormId const form) -> DiagnosticId {
    using Result = DiagnosticId;

    auto fields{read_fields(form, LanguageKeyword::EnumArray, 1, is_schema_enum_array_properties)};
    RETURN_IF_ERROR(fields);

    auto index{fields->required(diagnostics_, P::Index)};
    RETURN_IF_ERROR(index);
    auto index_type{named_type(*index)};
    RETURN_IF_ERROR(index_type);

    auto value{fields->required(diagnostics_, P::Value)};
    RETURN_IF_ERROR(value);
    auto value_type{named_type(*value)};
    RETURN_IF_ERROR(value_type);

    auto& arrays{graph_.enum_arrays_};
    arrays.index_type.push_back(*index_type);
    arrays.value_type.push_back(*value_type);

    return {};
}

auto SemanticAnalyzer::analyze_enum(TypeId record_id,
                                    FormId const form,
                                    TypeId owner,
                                    std::size_t start) -> DiagnosticId {
    using Result = DiagnosticId;

    assert(record_id.kind() == TypeKind::Enumeration);
    auto const head{owner.kind() == TypeKind::TaggedUnion ? P::Tag : P::Enum};
    auto fields{read_fields(form,
                            head,
                            1,
                            is_schema_enum_properties,
                            head == P::Tag ? nullptr : is_schema_enum_declarations)};
    RETURN_IF_ERROR(fields);

    auto& enums{graph_.enums_};
    auto const row{record_id.enumeration().value()};
    if (head == P::Tag) {
        assert(row < graph_.names_[record_id.kind()].size());
        ASSIGN_OR_RETURN(graph_.names_[record_id.kind()][row],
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
        auto const text{sources_.strings().view(*description)};
        if (text.find_first_of("\r\n") != std::string_view::npos || text.ends_with('\\')) {
            return diagnostics_.add<DiagnosticKind::EnumDescriptionMustFitOnOneCommentLine>(
                forms_.token_span(tokens_, fields->positional(0)));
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
        requested_width = bits->value();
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

    auto name{symbol(fields->positional(0), "record member name")};
    RETURN_IF_ERROR(name);
    auto type{named_type(fields->positional(1))};
    RETURN_IF_ERROR(type);

    auto& records{graph_.records_};
    assert(records.member_name.size() < std::numeric_limits<std::uint32_t>::max());
    auto const member{static_cast<std::uint32_t>(records.member_name.size())};
    records.member_name.push_back(*name);
    records.member_type.push_back(*type);
    detail::append_defaults(records.member_accessor_key, records.member_initializer);

    if (auto const key{fields->optional(P::EnumAccessor)}) {
        if (key->kind() != FormKind::List || forms_.children(*key).size() != 2) {
            return diagnostics_.add<DiagnosticKind::ExpectedEnumAccessorEnumEnumerator>(
                forms_.token_span(tokens_, *key));
        }

        auto const parts{forms_.children(*key)};
        if (parts[0].kind() != FormKind::Symbol) {
            return diagnostics_.add<DiagnosticKind::ExpectedALispbEnumReference>(
                forms_.token_span(tokens_, parts[0]));
        }

        auto accessor{named_type(parts[0])};
        RETURN_IF_ERROR(accessor);

        auto& enumeration{records.accessor_enum[owner.record().value()]};
        if (!packed || records.member_type[member] != TypeId::make_boolean() ||
            (enumeration && *enumeration != *accessor)) {
            return diagnostics_.add<DiagnosticKind::UnknownProperty>(
                forms_.token_span(tokens_, *key), "enum-accessor");
        }

        enumeration = *accessor;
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
            return diagnostics_.add<DiagnosticKind::ExpectedEqualityOrThreeWay>(
                forms_.token_span(tokens_, *value));
        }
    }

    auto& records{graph_.records_};

    auto const row{record_id.record().value()};
    auto const packed{kind == LanguageKeyword::PackedRecord};
    records.packed[row] = packed;
    auto const start{records.member_name.size()};
    FormId constructor{};

    for (auto const [declaration, nested_head] : fields->declarations()) {
        if (nested_head == LanguageKeyword::Member) {
            RETURN_IF_ERROR(analyze_record_member(record_id, declaration, packed));
        } else if (nested_head == P::Constructor) {
            if (packed) {
                return diagnostics_.add<DiagnosticKind::UnexpectedNestedDeclaration>(
                    forms_.token_span(tokens_, declaration), "constructor");
            }

            if (constructor.is_valid()) {
                return diagnostics_.add<DiagnosticKind::DuplicateRecordConstructor>(
                    forms_.token_span(tokens_, declaration));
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

    auto& unions{graph_.tagged_unions_};

    std::optional<FormId> tag_form;
    auto const case_start{unions.case_types.size()};
    auto const start{graph_.enums_.enumerator_name.size()};

    for (auto const [declaration, head] : fields->declarations()) {
        if (head == LanguageKeyword::Tag) {
            if (tag_form) {
                return diagnostics_.add<DiagnosticKind::TaggedUnionHasMoreThanOneTag>(
                    forms_.token_span(tokens_, declaration));
            }

            tag_form = declaration;
            continue;
        }

        auto const parts{forms_.children(declaration)};
        auto const has_payload{parts.size() > 2 && !property_key(tokens_, forms_, parts[2])};
        auto alternative_result{read_fields(declaration,
                                            LanguageKeyword::Case,
                                            has_payload ? 2U : 1U,
                                            is_schema_enumerator_properties)};
        RETURN_IF_ERROR(alternative_result);
        auto const alternative{std::move(*alternative_result)};

        RETURN_IF_ERROR(analyze_enumerator(id, alternative, start));

        std::optional<TypeId> payload;
        if (has_payload) {
            ASSIGN_OR_RETURN(payload, named_type(alternative.positional(1)));
        }
        unions.case_types.push_back(payload);
    }

    if (!tag_form) {
        return diagnostics_.add<DiagnosticKind::ExpectedForm>(forms_.token_span(tokens_, form),
                                                              P::Tag);
    }

    if (case_start == unions.case_types.size()) {
        return diagnostics_.add<DiagnosticKind::TaggedUnionRequiresAtLeastOneCase>(
            forms_.token_span(tokens_, form));
    }

    auto const row{id.tagged_union().value()};
    auto const tag{unions.tags[row]};
    RETURN_IF_ERROR(analyze_enum(tag, *tag_form, id, start));
    unions.case_ranges[row] = declaration_range(case_start, unions.case_types.size());

    return {};
}

auto SemanticAnalyzer::read_integer_domain(FormId form, Fields const& fields, TypeId type)
    -> DiagnosticId {
    using Result = DiagnosticId;

    auto const span{forms_.token_span(tokens_, form)};
    auto const ctx{"Integer scalar"};
    std::optional<BitWidth> bit_width;
    auto const width_form{fields.optional(P::BitWidth)};
    auto const sign{fields.optional(P::Signed)};

    if (width_form) {
        ASSIGN_OR_RETURN(bit_width, width(*width_form, "integer scalar bit width"));
    }

    bool signedness{};
    if (sign) {
        ASSIGN_OR_RETURN(signedness, interpreter_.boolean(*sign, to_serialized_string(P::Signed)));
    }

    auto const lower{fields.optional(P::Minimum)};
    auto const upper{fields.optional(P::Maximum)};
    if (!bit_width && (!lower || !upper)) {
        return diagnostics_
            .add<DiagnosticKind::IntegerScalarRequiresBitWidthOrBothMinimumAndMaximum>(span);
    }

    auto [minimum_value,
          maximum_value]{integer_range(bit_width ? bit_width->value() : 64U, signedness)};
    if (lower) {
        ASSIGN_OR_RETURN(minimum_value, interpreter_.integer(*lower, "integer minimum"));
    }

    if (upper) {
        ASSIGN_OR_RETURN(maximum_value, interpreter_.integer(*upper, "integer maximum"));
    }

    std::vector<NamedCode> named_codes;

    if (maximum_value < minimum_value) {
        return diagnostics_.add<DiagnosticKind::MinimumExceedsMaximum>(span, ctx);
    }

    if (!signedness && minimum_value.negative) {
        return diagnostics_.add<DiagnosticKind::UnsignedDomainContainsANegativeValue>(span, ctx);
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

        auto operand{item->required(diagnostics_, P::Value)};
        RETURN_IF_ERROR(operand);
        ASSIGN_OR_RETURN(code.value, interpreter_.integer(*operand, "integer code value"));
        named_codes.push_back(code);

        auto const [name, value]{code};
        auto const code_context{std::format("{} code '{}'", ctx, sources_.strings().view(name))};

        if (!code_names.insert(name).second) {
            return diagnostics_.add<DiagnosticKind::HasDuplicateCode>(
                span, ctx, sources_.strings().view(name));
        }

        if (!code_values.insert(value).second) {
            return diagnostics_.add<DiagnosticKind::HasDuplicateCodeValue>(span, ctx, value);
        }

        if (!signedness && value.negative) {
            return diagnostics_.add<DiagnosticKind::IsNegativeInAnUnsignedDomain>(span,
                                                                                  code_context);
        }

        required_minimum = std::min(required_minimum, value);
        required_maximum = std::max(required_maximum, value);
    }

    auto const minimum_bits{
        minimum_packed_integer_bits(required_minimum, required_maximum, signedness)};
    if (!minimum_bits.has_value()) {
        return diagnostics_.add<DiagnosticKind::DomainDoesNotFitTheSupported164BitRange>(span, ctx);
    }

    if (bit_width.has_value() && bit_width->value() < *minimum_bits) {
        return diagnostics_.add<DiagnosticKind::BitWidthIsSmallerThanTheRequiredBits>(
            span, ctx, bit_width->value(), *minimum_bits);
    }

    auto const effective{bit_width.value_or(BitWidth{*minimum_bits})};
    auto const range{integer_range(effective.value(), signedness)};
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

    auto const row{type.integer_scalar().value()};
    auto& domains{graph_.integer_scalars_};
    assert(row == domains.base_types.size());
    assert(row == domains.minimum_value.size());
    assert(row == domains.maximum_value.size());
    assert(row == domains.covers_encoding.size());

    domains.base_types.push_back(signedness ? TypeId::make_signed_integer(effective)
                                            : TypeId::make_unsigned_integer(effective));
    domains.minimum_value.push_back(minimum_value);
    domains.maximum_value.push_back(maximum_value);
    domains.named_codes.emplace_back();
    domains.named_codes.set(row, named_codes);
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
            return analyze_enum(type, form, type, graph_.enums_.enumerator_name.size());
        case LanguageKeyword::EnumArray:
            assert(graph_.enum_arrays_.index_type.size() == type.enum_array().value());
            assert(graph_.enum_arrays_.value_type.size() == type.enum_array().value());
            return analyze_enum_array(form);
        case LanguageKeyword::FloatingPoint: {
            auto fields{read_fields(form, kind, 1, is_float_properties)};
            RETURN_IF_ERROR(fields);
            auto format{fields->required(diagnostics_, P::Format)};
            RETURN_IF_ERROR(format);
            auto value{keyword(*format, "floating-point format", is_schema_float_format)};
            RETURN_IF_ERROR(value);

            auto const base{*value == P::Ieee754Binary32 ? FloatingPointFormat::Ieee754Binary32
                                                         : FloatingPointFormat::Ieee754Binary64};
            auto& bases{graph_.floating_point_base_types_};
            assert(type.floating_point_scalar().value() == bases.size());
            bases.push_back(TypeId::make_floating_point(base));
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

    assert(&bindings == &module_lookups_);

    auto const module_count{root_form_spans.size()};
    for (std::uint32_t module_index{}; module_index < module_count; ++module_index) {
        ModuleId const owner_module{module_index};
        for (auto form : forms_.ids(root_form_spans[module_index])) {
            if (forms_.head_keyword(tokens_, form) != P::Definition) {
                continue;
            }

            auto const children{forms_.children(form)};
            if (children.size() != 3 || children[1].kind() != FormKind::Symbol) {
                return diagnostics_.add<DiagnosticKind::InvalidBindingDeclaration>(
                    forms_.token_span(tokens_, form));
            }

            auto name{symbol(children[1], "binding")};
            RETURN_IF_ERROR(name);

            auto const row{static_cast<std::uint32_t>(bindings.declaration_count())};
            RETURN_IF_ERROR(bindings.bind(
                diagnostics_, tokens_, forms_, owner_module, *name, form, P::Definition, row));
        }
    }

    return {};
}

auto SemanticAnalyzer::bind_module(ModuleId owner_module,
                                   std::span<FormId const> expanded_ids,
                                   ModuleLookups& bindings) -> DiagnosticId {
    using Result = DiagnosticId;

    assert(&bindings == &module_lookups_);

    for (auto form : expanded_ids) {
        auto const word{forms_.head_keyword(tokens_, form)};
        if (word == P::Definition) {
            continue;
        }

        if (!word || !is_declaration_form(*word) || forms_.children(form).size() < 2) {
            return diagnostics_.add<DiagnosticKind::UnknownTopLevelLispbDeclaration>(
                forms_.token_span(tokens_, form), forms_.head(sources_.strings(), tokens_, form));
        }

        if (!is_type_declaration(*word)) {
            continue;
        }

        auto name{symbol(forms_.child(form, 1), "declaration name")};
        RETURN_IF_ERROR(name);

        if (*word == P::TaggedUnion) {
            graph_.tagged_unions_.tags.push_back(graph_.register_type(TypeKind::Enumeration));
        }
        auto const type{graph_.register_type(type_kind(*word))};

        RETURN_IF_ERROR(bindings.bind(
            diagnostics_, tokens_, forms_, owner_module, *name, form, *word, metadata_row(type)));
    }

    return {};
}

auto SemanticAnalyzer::named_type(FormId form, TypeUse use) -> ErrorOr<TypeId> {
    using Result = ErrorOr<TypeId>;

    if (use == TypeUse::operand) {
        auto const token{forms_.token(form)};
        if (form.kind() != FormKind::Symbol) {
            return err<Result>(diagnostics_.add<DiagnosticKind::UnknownLogicalTypeReference>(
                forms_.token_span(tokens_, form), tokens_.text(sources_.strings(), token)));
        }

        if (tokens_.keyword(token) == P::Bool) {
            return ok<Result>(TypeId::make_boolean());
        }
    }

    auto name{symbol(form, use == TypeUse::operand ? "type reference" : "exported type")};
    RETURN_IF_ERROR(name);
    auto const row{module_lookups_.lookup(tokens_, module_, *name)};
    if (!row || !is_type_declaration(module_lookups_.declaration_kind(*row))) {
        return err<Result>(diagnostics_.add<DiagnosticKind::UnknownLogicalTypeReference>(
            forms_.token_span(tokens_, form), sources_.strings().view(*name)));
    }

    auto const kind{type_kind(module_lookups_.declaration_kind(*row))};
    return ok<Result>(
        TypeGraph::declaration_id(kind, TypeLocalIdx{module_lookups_.kind_payload_index(*row)}));
}

auto SemanticAnalyzer::claim_cpp_export(FormId form) -> ErrorOr<TypeId> {
    using Result = ErrorOr<TypeId>;
    auto type{named_type(form, TypeUse::export_target)};
    RETURN_IF_ERROR(type);
    if (!assigned_.insert(*type).second) {
        return err<Result>(diagnostics_.add<DiagnosticKind::DuplicateExport>(
            forms_.token_span(tokens_, form), "C++", str(graph_.name(*type))));
    }
    return type;
}

auto SemanticAnalyzer::analyze_map(FormId form) -> DiagnosticId {
    using Result = DiagnosticId;

    auto fields{read_fields(form, P::Map, 2, is_cpp_map_properties)};
    RETURN_IF_ERROR(fields);

    auto id{claim_cpp_export(fields->positional(0))};
    RETURN_IF_ERROR(id);

    auto spelling{text_id(fields->positional(1), "C++ spelling")};
    RETURN_IF_ERROR(spelling);
    auto header{optional_string(*fields, P::Header)};
    RETURN_IF_ERROR(header);
    if (*spelling == StringId{} || *header == StringId{}) {
        return diagnostics_.add<DiagnosticKind::InvalidExport>(
            forms_.token_span(tokens_, form), "C++", sources_.strings().view(graph_.name(*id)));
    }

    requests_.mappings.emplace(
        *id,
        cpp::Mapping{*spelling, header->value_or(StringId{}), forms_.token_span(tokens_, form)});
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
        auto const body{forms_.children(spaces.front().form)};

        if (!names.empty() || spaces.size() != 1 || body.size() < 3) {
            return err<Result>(diagnostics_.add<DiagnosticKind::InvalidExport>(
                forms_.token_span(tokens_, form), "C++", "namespace"));
        }

        ASSIGN_OR_RETURN(settings->namespace_name, analyze_namespace(body[1], settings->header));
        names = body.subspan(2);
    }

    if (names.empty() || sources_.strings().view(settings->header).empty()) {
        return err<Result>(diagnostics_.add<DiagnosticKind::InvalidExport>(
            forms_.token_span(tokens_, form), "C++", "header"));
    }

    std::vector<TypeId> members;

    for (auto name : names) {
        auto binding{claim_cpp_export(name)};
        RETURN_IF_ERROR(binding);
        auto const type{*binding};
        if (type.kind() == TypeKind::FloatingPointScalar) {
            return err<Result>(diagnostics_.add<DiagnosticKind::InvalidExport>(
                forms_.token_span(tokens_, name),
                "C++",
                sources_.strings().view(graph_.name(type))));
        }

        if (type.kind() == TypeKind::TaggedUnion) {
            members.push_back(graph_.tagged_unions_.tags[type.tagged_union().value()]);
        }
        members.push_back(type);
    }

    return ok<Result>(std::move(*settings), std::move(members));
}

auto SemanticAnalyzer::analyze(std::span<FormSpan const> root_form_spans,
                               S7Exports& exports,
                               Exprs& exprs) -> DiagnosticId {
    using Result = DiagnosticId;

    assert(!graph_.names_[TypeKind::Boolean].empty());
    assert(!graph_.names_[TypeKind::Macro].empty());
    assert(!graph_.names_[TypeKind::ExportCpp].empty());
    assert(!graph_.names_[TypeKind::ExportS7].empty());
    graph_.names_[TypeKind::Boolean][0] = sources_.strings().intern("bool");
    graph_.names_[TypeKind::Macro][0] = sources_.strings().intern("macro");
    graph_.names_[TypeKind::ExportCpp][0] = sources_.strings().intern("export-cpp");
    graph_.names_[TypeKind::ExportS7][0] = sources_.strings().intern("export-s7");

    auto const count{module_lookups_.declaration_count()};
    for (std::size_t row{}; row < count; ++row) {
        auto const word{module_lookups_.declaration_kind(row)};
        if (!is_type_declaration(word)) {
            continue;
        }

        auto const index{module_lookups_.kind_payload_index(row)};
        auto const type{TypeGraph::declaration_id(type_kind(word), TypeLocalIdx{index})};
        module_ = module_lookups_.owner_module(row);
        assert(index < graph_.names_[type.kind()].size());
        graph_.names_[type.kind()][index] = module_lookups_.name(row);
        RETURN_IF_ERROR(analyze_declaration(type, {module_lookups_.declaration_form(row), word}));
    }

    RETURN_IF_ERROR(finalize());

    auto const module_count{root_form_spans.size()};
    for (std::uint32_t module_index{}; module_index < module_count; ++module_index) {
        module_ = ModuleId{module_index};
        for (auto form : forms_.ids(root_form_spans[module_index])) {
            auto const word{forms_.head_keyword(tokens_, form)};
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
                        auto target{named_type(post->positional(0), TypeUse::export_target)};
                        RETURN_IF_ERROR(target);
                        if (target->kind() != TypeKind::Record &&
                            target->kind() != TypeKind::IntegerScalar &&
                            target->kind() != TypeKind::TaggedUnion) {
                            return diagnostics_.add<DiagnosticKind::InvalidExport>(
                                forms_.token_span(tokens_, child.form),
                                "C++",
                                sources_.strings().view(graph_.name(*target)));
                        }

                        auto const fragment{post->positional(1)};
                        auto const token{forms_.token(fragment)};
                        if (fragment.kind() != FormKind::RawLiteral ||
                            tokens_.keyword(token) != P::Cpp) {
                            return diagnostics_.add<DiagnosticKind::RequiresACppRawLiteralGot>(
                                forms_.token_span(tokens_, fragment),
                                P::Post,
                                tokens_.tag(sources_.strings(), token));
                        }

                        requests_.post_targets.push_back(*target);
                        requests_.post_fragments.push_back(tokens_.text_id(token));
                    } else {
                        ASSIGN_OR_RETURN(requests_.headers.emplace_back(),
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
