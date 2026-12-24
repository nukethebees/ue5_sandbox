#include "semantic_analysis.h"

#include "interpreter.h"
#include "property.h"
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

auto SemanticAnalyzer::operands(FormId form, P kind, std::size_t required)
    -> ErrorOr<std::span<FormId const>> {
    using Result = ErrorOr<std::span<FormId const>>;
    auto const args{forms_.children(form).subspan(1)};
    if (args.size() < required) {
        return err<Result>(diagnostics_.add<DiagnosticKind::PositionalCount>(
            forms_.token_span(tokens_, form), kind, required));
    }

    return ok<Result>(args);
}

auto SemanticAnalyzer::keyword(FormId form, std::string_view purpose, bool (*allowed)(P) noexcept)
    -> ErrorOr<P> {
    using Result = ErrorOr<P>;

    auto spelling{forms_.text_id(diagnostics_, tokens_, form, purpose)};
    RETURN_IF_ERROR(spelling);
    if (auto const value{tokens_.keyword(forms_.token(form))}; value && allowed(*value)) {
        return ok<Result>(*value);
    }

    return err<Result>(diagnostics_.add<DiagnosticKind::UnknownKeyword>(
        forms_.token_span(tokens_, form), purpose, *spelling));
}

auto SemanticAnalyzer::enum_helpers(FormId list) -> ErrorOr<std::vector<P>> {
    using Result = ErrorOr<std::vector<P>>;

    auto const purpose{to_serialized_string(P::Helpers)};
    if (list.kind() != FormKind::List) {
        return err<Result>(diagnostics_.add<DiagnosticKind::MustBeAList>(
            forms_.token_span(tokens_, list), purpose));
    }

    KeywordMask seen;
    std::vector<P> values;
    for (auto item : forms_.children(list)) {
        auto value{keyword(item, purpose, is_schema_enum_helper)};
        RETURN_IF_ERROR(value);
        auto const index{std::to_underlying(*value)};
        if (seen.test(index)) {
            return err<Result>(diagnostics_.add<DiagnosticKind::HasAnInvalidOrDuplicateHelper>(
                forms_.token_span(tokens_, item), purpose));
        }

        seen.set(index);
        values.push_back(*value);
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

auto SemanticAnalyzer::read_fields(ClassifiedForm item,
                                   std::size_t positionals,
                                   Fields::Predicate properties,
                                   Fields::Predicate children) -> ErrorOr<Fields> {
    return Fields::make(
        diagnostics_, sources_, tokens_, forms_, item, positionals, properties, children);
}

auto SemanticAnalyzer::optional_string(Fields const& fields, LanguageKeyword key)
    -> ErrorOr<std::optional<StringId>> {
    using Result = ErrorOr<std::optional<StringId>>;

    auto const value{fields.optional(key)};
    if (!value) {
        return ok<Result>(std::nullopt);
    }

    auto id{forms_.text_id(diagnostics_, tokens_, *value, to_serialized_string(key))};
    RETURN_IF_ERROR(id);

    return ok<Result>(*id);
}

auto SemanticAnalyzer::string_list(FormId form, LanguageKeyword key)
    -> ErrorOr<std::vector<StringId>> {
    using Result = ErrorOr<std::vector<StringId>>;

    auto const purpose{to_serialized_string(key)};
    if (form.kind() != FormKind::List) {
        return err<Result>(diagnostics_.add<DiagnosticKind::MustBeAList>(
            forms_.token_span(tokens_, form), purpose));
    }

    auto const children{forms_.children(form)};
    std::vector<StringId> result;
    result.reserve(children.size());

    auto const identifiers{key == P::Groups || key == P::ContiguousGroups};
    for (auto const child : children) {
        ASSIGN_OR_RETURN(result.emplace_back(),
                         identifiers
                             ? forms_.identifier(diagnostics_, sources_, tokens_, child, purpose)
                             : forms_.text_id(diagnostics_, tokens_, child, purpose));
    }

    return ok<Result>(std::move(result));
}

auto SemanticAnalyzer::optional_list(Fields const& fields, LanguageKeyword key)
    -> ErrorOr<std::vector<StringId>> {
    using Result = ErrorOr<std::vector<StringId>>;

    if (auto const value{fields.optional(key)}) {
        return string_list(*value, key);
    }

    return ok<Result>();
}

auto SemanticAnalyzer::cpp_lines_or(Fields const& fields, LanguageKeyword const key)
    -> ErrorOr<std::vector<StringId>> {
    using Result = ErrorOr<std::vector<StringId>>;

    auto const value{fields.optional(key)};
    if (!value.has_value()) {
        return ok<Result>(std::vector<StringId>{});
    }

    if (value->kind() != FormKind::RawLiteral) {
        return string_list(*value, key);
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

auto SemanticAnalyzer::boolean_or(Fields const& fields, LanguageKeyword const key)
    -> ErrorOr<bool> {
    using Result = ErrorOr<bool>;

    auto const value{fields.optional(key)};
    if (value) {
        return interpreter_.boolean(*value, to_serialized_string(key));
    }

    return ok<Result>(false);
}

auto SemanticAnalyzer::analyze_initializer(FormId form) -> ErrorOr<Initializer> {
    using Result = ErrorOr<Initializer>;

    auto& values{graph_.records_.initializer_values};
    auto const add = [&](InitializerKind kind, auto& column, auto value) {
        auto const index{static_cast<std::uint32_t>(column.size())};
        column.push_back(value);

        return Initializer{kind, index};
    };

    if (form.kind() == FormKind::RawLiteral) {
        auto const token{forms_.token(form)};
        if (tokens_.keyword(token) != P::Cpp) {
            return err<Result>(diagnostics_.add<DiagnosticKind::ExpectedAInitializer>(
                forms_.token_span(tokens_, form), P::Cpp));
        }

        return ok<Result>(add(InitializerKind::target, values.texts, tokens_.text_id(token)));
    }

    auto id_result{interpreter_.eval(form)};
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
        forms_.token_span(tokens_, form)));
}

auto SemanticAnalyzer::analyze_column(FormId form) -> DiagnosticId {
    using Result = DiagnosticId;

    auto args{operands(form, P::Column, 2)};
    RETURN_IF_ERROR(args);
    auto name{forms_.identifier(diagnostics_, sources_, tokens_, (*args)[0], "column name")};
    RETURN_IF_ERROR(name);
    auto type{named_type((*args)[1])};
    RETURN_IF_ERROR(type);

    auto& soas{graph_.soas_};
    auto const column{soas.append_column(*type)};
    soas.column_name[column] = *name;

    KeywordMask seen;
    for (auto child : args->subspan(2)) {
        auto key{unique_property(diagnostics_, tokens_, forms_, child, seen)};
        RETURN_IF_ERROR(key);
        auto const value{forms_.children(child)[1]};
        switch (*key) {
            case P::EquivalentMember:
                ASSIGN_OR_RETURN(
                    soas.column_equivalent_member[column],
                    forms_.identifier(diagnostics_, sources_, tokens_, value, "equivalent-member"));
                break;
            case P::EquivalentAccessor:
                ASSIGN_OR_RETURN(soas.column_equivalent_accessor[column],
                                 interpreter_.boolean(value, "equivalent-accessor"));
                break;
            default:
                return unexpected_child(diagnostics_, tokens_, forms_, child);
        }
    }

    return {};
}

auto SemanticAnalyzer::analyze_soa(TypeId record_id, FormId form) -> DiagnosticId {
    using Result = DiagnosticId;

    auto& soas{graph_.soas_};
    auto const start{soas.column_name.size()};
    auto const row{record_id.table().value()};
    auto& equivalent{soas.equivalent_type[row]};
    for (auto child : forms_.children(form).subspan(2)) {
        if (forms_.head_keyword(tokens_, child) == P::Column) {
            RETURN_IF_ERROR(analyze_column(child));
            continue;
        }

        if (property_keyword(tokens_, forms_, child) != P::EquivalentType) {
            return unexpected_child(diagnostics_, tokens_, forms_, child);
        }
        if (equivalent) {
            return duplicate_property(diagnostics_, tokens_, forms_, child);
        }

        ASSIGN_OR_RETURN(equivalent, named_type(forms_.children(child)[1]));
    }

    soas.member_ranges[row] = declaration_range(start, soas.column_name.size());
    return {};
}

auto SemanticAnalyzer::analyze_namespace(FormId form, StringId header_path) -> ErrorOr<StringId> {
    using Result = ErrorOr<StringId>;
    auto name{forms_.text_id(diagnostics_, tokens_, form, "namespace")};
    RETURN_IF_ERROR(name);
    if (!name->value) {
        return err<Result>(diagnostics_.add<DiagnosticKind::MustNotBeEmpty>(
            forms_.token_span(tokens_, form),
            std::format("Module '{}' namespace", sources_.strings().view(header_path))));
    }
    return name;
}

auto SemanticAnalyzer::analyze_header_options(Fields const& fields) -> ErrorOr<cpp::FileOptions> {
    using Result = ErrorOr<cpp::FileOptions>;

    cpp::FileOptions file_options;
    ASSIGN_OR_RETURN(file_options.header,
                     forms_.text_id(diagnostics_, tokens_, fields.positional(0), "header path"));

    ASSIGN_OR_RETURN(file_options.prelude_lines, cpp_lines_or(fields, P::Prelude));
    ASSIGN_OR_RETURN(file_options.epilogue_lines, cpp_lines_or(fields, P::Epilogue));
    return ok<Result>(std::move(file_options));
}

auto SemanticAnalyzer::analyze_enumerator(TypeId owner, FormId form, std::size_t start)
    -> DiagnosticId {
    using Result = DiagnosticId;

    auto const is_case{owner.kind() == TypeKind::TaggedUnion};
    auto args{operands(form, is_case ? P::Case : P::Value, 1)};
    RETURN_IF_ERROR(args);

    auto& enums{graph_.enums_};
    auto const id{enums.append_enumerator()};
    ASSIGN_OR_RETURN(
        enums.enumerator_name[id],
        forms_.identifier(diagnostics_, sources_, tokens_, args->front(), "enumerator name"));

    auto properties{args->subspan(1)};
    if (is_case) {
        std::optional<TypeId> payload;
        if (!properties.empty()) {
            auto const first{properties.front()};
            if (is_leaf(first.kind()) || !property_key(tokens_, forms_, forms_.children(first))) {
                ASSIGN_OR_RETURN(payload, named_type(first));
                properties = properties.subspan(1);
            }
        }

        graph_.tagged_unions_.case_types.push_back(payload);
    }

    KeywordMask seen;
    for (auto child : properties) {
        auto key{unique_property(diagnostics_, tokens_, forms_, child, seen)};
        RETURN_IF_ERROR(key);
        auto const value{forms_.children(child)[1]};
        switch (*key) {
            case P::Value:
                ASSIGN_OR_RETURN(enums.enumerator_code[id],
                                 interpreter_.integer(value, "enum value"));
                break;
            case P::DisplayName:
            case P::SerializedName: {
                auto name{forms_.text_id(diagnostics_, tokens_, value, to_serialized_string(*key))};
                RETURN_IF_ERROR(name);
                auto const display{*key == P::DisplayName};
                if (!name->value) {
                    return diagnostics_.add<DiagnosticKind::MustNotBeEmpty>(
                        forms_.token_span(tokens_, value),
                        std::format("Enum '{}' value '{}' {} name",
                                    sources_.strings().view(graph_.name(owner)),
                                    sources_.strings().view(enums.enumerator_name[id]),
                                    display ? "display" : "serialized"));
                }

                auto& names{display ? enums.enumerator_display_name
                                    : enums.enumerator_serialized_name};
                names[id] = *name;
                break;
            }
            case P::Groups: {
                auto groups{string_list(value, *key)};
                RETURN_IF_ERROR(groups);
                enums.enumerator_groups.set(id, *groups);
                break;
            }
            default:
                return unexpected_child(diagnostics_, tokens_, forms_, child);
        }
    }

    if (!seen.test(std::to_underlying(P::Value)) && id > start) {
        auto const previous{enums.enumerator_code[id - 1]};
        if (previous.negative) {
            enums.enumerator_code[id] = SignedMagnitude::from_parts(true, previous.magnitude - 1);
        } else if (previous.magnitude == (std::numeric_limits<std::uint64_t>::max)()) {
            auto const kind{is_case ? "Tagged union" : "Enum"};
            return diagnostics_.add<DiagnosticKind::ImplicitEnumeratorOverflow>(
                forms_.token_span(tokens_, args->front()),
                std::format("{} '{}'", kind, sources_.strings().view(graph_.name(owner))),
                enums.enumerator_name[id]);
        } else {
            enums.enumerator_code[id] = SignedMagnitude{previous.magnitude + 1};
        }
    }

    return {};
}

auto SemanticAnalyzer::analyze_enum_array(FormId form) -> DiagnosticId {
    using Result = DiagnosticId;

    std::optional<TypeId> index_type;
    std::optional<TypeId> value_type;
    for (auto child : forms_.children(form).subspan(2)) {
        auto const key{property_keyword(tokens_, forms_, child)};
        if (key != P::Index && key != P::Value) {
            return unexpected_child(diagnostics_, tokens_, forms_, child);
        }

        auto& type{key == P::Index ? index_type : value_type};
        if (type) {
            return duplicate_property(diagnostics_, tokens_, forms_, child);
        }

        ASSIGN_OR_RETURN(type, named_type(forms_.children(child)[1]));
    }

    if (!index_type || !value_type) {
        return diagnostics_.add<DiagnosticKind::MissingRequiredProperty>(
            forms_.token_span(tokens_, form), index_type ? P::Value : P::Index);
    }

    auto& arrays{graph_.enum_arrays_};
    arrays.index_type.push_back(*index_type);
    arrays.value_type.push_back(*value_type);
    return {};
}

auto SemanticAnalyzer::analyze_enum(TypeId record_id, FormId form, TypeId owner, std::size_t start)
    -> DiagnosticId {
    using Result = DiagnosticId;

    assert(record_id.kind() == TypeKind::Enumeration);
    auto& enums{graph_.enums_};
    auto const row{record_id.enumeration().value()};
    auto const tag{owner.kind() == TypeKind::TaggedUnion};
    if (tag) {
        auto args{operands(form, P::Tag, 1)};
        RETURN_IF_ERROR(args);
        assert(row < graph_.names_[record_id.kind()].size());
        ASSIGN_OR_RETURN(
            graph_.names_[record_id.kind()][row],
            forms_.identifier(diagnostics_, sources_, tokens_, args->front(), "enum name"));
    }

    std::optional<std::uint8_t> requested_width;
    KeywordMask seen;
    auto const parts{forms_.children(form)};
    for (auto child : parts.subspan(2)) {
        if (!tag && forms_.head_keyword(tokens_, child) == P::Value) {
            RETURN_IF_ERROR(analyze_enumerator(record_id, child, start));
            continue;
        }

        auto key{unique_property(diagnostics_, tokens_, forms_, child, seen)};
        RETURN_IF_ERROR(key);
        auto const value{forms_.children(child)[1]};
        switch (*key) {
            case P::Description: {
                auto& description{enums.description[row]};
                ASSIGN_OR_RETURN(description,
                                 forms_.text_id(diagnostics_, tokens_, value, "description"));
                auto const text{sources_.strings().view(*description)};
                if (text.find_first_of("\r\n") != std::string_view::npos || text.ends_with('\\')) {
                    return diagnostics_.add<DiagnosticKind::EnumDescriptionMustFitOnOneCommentLine>(
                        forms_.token_span(tokens_, parts[1]));
                }
                break;
            }
            case P::ContiguousGroups: {
                auto groups{string_list(value, *key)};
                RETURN_IF_ERROR(groups);
                enums.contiguous_groups.set(row, *groups);
                break;
            }
            case P::BitWidth: {
                auto bits{width(value, "enum bit width")};
                RETURN_IF_ERROR(bits);
                requested_width = bits->value();
                break;
            }
            case P::EnumArray:
                ASSIGN_OR_RETURN(enums.enum_array[row], interpreter_.boolean(value, "enum-array"));
                break;
            case P::Helpers: {
                auto helpers{enum_helpers(value)};
                RETURN_IF_ERROR(helpers);
                enums.helpers.set(row, *helpers);
                break;
            }
            default:
                return unexpected_child(diagnostics_, tokens_, forms_, child);
        }
    }

    enums.value_ranges[row] = declaration_range(start, enums.enumerator_name.size());
    return resolve_enum(record_id, owner, requested_width);
}

auto SemanticAnalyzer::analyze_record_member(TypeId owner, FormId form, bool packed)
    -> DiagnosticId {
    using Result = DiagnosticId;

    auto args{operands(form, P::Member, 2)};
    RETURN_IF_ERROR(args);
    auto name{forms_.identifier(diagnostics_, sources_, tokens_, (*args)[0], "record member name")};
    RETURN_IF_ERROR(name);
    auto type{named_type((*args)[1])};
    RETURN_IF_ERROR(type);

    auto& records{graph_.records_};
    assert(records.member_name.size() < std::numeric_limits<std::uint32_t>::max());
    auto const member{static_cast<std::uint32_t>(records.member_name.size())};
    records.member_name.push_back(*name);
    records.member_type.push_back(*type);
    detail::append_defaults(records.member_accessor_key, records.member_initializer);

    for (auto child : args->subspan(2)) {
        auto const key{property_keyword(tokens_, forms_, child)};
        if (!packed && key == P::Default) {
            auto& initializer{records.member_initializer[member]};
            if (initializer.kind != InitializerKind::absent) {
                return duplicate_property(diagnostics_, tokens_, forms_, child);
            }

            ASSIGN_OR_RETURN(initializer, analyze_initializer(forms_.children(child)[1]));
            continue;
        }

        if (key != P::EnumAccessor) {
            return unexpected_child(diagnostics_, tokens_, forms_, child);
        }
        if (records.member_accessor_key[member].value) {
            return duplicate_property(diagnostics_, tokens_, forms_, child);
        }

        auto const value{forms_.children(child)[1]};
        auto const parts{value.kind() == FormKind::List ? forms_.children(value)
                                                        : std::span<FormId const>{}};
        if (parts.size() != 2) {
            return diagnostics_.add<DiagnosticKind::ExpectedEnumAccessorEnumEnumerator>(
                forms_.token_span(tokens_, value));
        }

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
                forms_.token_span(tokens_, value), "enum-accessor");
        }

        enumeration = *accessor;
        ASSIGN_OR_RETURN(
            records.member_accessor_key[member],
            forms_.identifier(diagnostics_, sources_, tokens_, parts[1], "accessor enumerator"));
    }

    return {};
}

auto SemanticAnalyzer::analyze_record(TypeId record_id, FormId form, bool packed) -> DiagnosticId {
    using Result = DiagnosticId;

    auto& records{graph_.records_};
    auto const row{record_id.record().value()};
    records.packed[row] = packed;
    auto const start{records.member_name.size()};
    FormId constructor{};
    KeywordMask seen;
    for (auto child : forms_.children(form).subspan(2)) {
        auto const head{forms_.head_keyword(tokens_, child)};
        if (head == P::Member) {
            RETURN_IF_ERROR(analyze_record_member(record_id, child, packed));
            continue;
        }
        if (!packed && head == P::Constructor) {
            if (constructor.is_valid()) {
                return diagnostics_.add<DiagnosticKind::DuplicateRecordConstructor>(
                    forms_.token_span(tokens_, child));
            }

            constructor = child;
            continue;
        }

        auto key{unique_property(diagnostics_, tokens_, forms_, child, seen)};
        RETURN_IF_ERROR(key);
        auto const value{forms_.children(child)[1]};
        switch (*key) {
            case P::Comparison:
                ASSIGN_OR_RETURN(records.comparison[row],
                                 keyword(value, "record comparison", is_schema_comparison));
                if (records.comparison[row] == P::None) {
                    return diagnostics_.add<DiagnosticKind::ExpectedEqualityOrThreeWay>(
                        forms_.token_span(tokens_, value));
                }
                break;
            case P::InvalidValue: {
                auto const purpose{"invalid value"};
                auto number{interpreter_.integer(value, purpose)};
                RETURN_IF_ERROR(number);
                if (number->negative) {
                    return diagnostics_.add<DiagnosticKind::RequiresANonnegativeIntegerGot>(
                        forms_.span(tokens_, value), purpose, number->magnitude);
                }

                records.invalid_value[row] = number->magnitude;
                break;
            }
            case P::GenerateMemberNames:
                ASSIGN_OR_RETURN(records.generate_member_names[row],
                                 interpreter_.boolean(value, "generate-member-names"));
                break;
            default:
                return unexpected_child(diagnostics_, tokens_, forms_, child);
        }
    }

    records.member_ranges[row] = declaration_range(start, records.member_name.size());
    if (!packed) {
        RETURN_IF_ERROR(analyze_constructor(record_id, constructor));
    }

    return {};
}

auto SemanticAnalyzer::analyze_tagged_union(TypeId id, FormId form) -> DiagnosticId {
    using Result = DiagnosticId;

    auto& unions{graph_.tagged_unions_};
    auto const case_start{unions.case_types.size()};
    auto const start{graph_.enums_.enumerator_name.size()};
    FormId tag_form{};
    for (auto child : forms_.children(form).subspan(2)) {
        auto const head{forms_.head_keyword(tokens_, child)};
        if (head == P::Tag) {
            if (tag_form.is_valid()) {
                return diagnostics_.add<DiagnosticKind::TaggedUnionHasMoreThanOneTag>(
                    forms_.token_span(tokens_, child));
            }

            tag_form = child;
        } else if (head == P::Case) {
            RETURN_IF_ERROR(analyze_enumerator(id, child, start));
        } else {
            return unexpected_child(diagnostics_, tokens_, forms_, child);
        }
    }

    if (!tag_form.is_valid()) {
        return diagnostics_.add<DiagnosticKind::ExpectedForm>(forms_.token_span(tokens_, form),
                                                              P::Tag);
    }

    if (case_start == unions.case_types.size()) {
        return diagnostics_.add<DiagnosticKind::TaggedUnionRequiresAtLeastOneCase>(
            forms_.token_span(tokens_, form));
    }

    auto const row{id.tagged_union().value()};
    RETURN_IF_ERROR(analyze_enum(unions.tags[row], tag_form, id, start));
    unions.case_ranges[row] = declaration_range(case_start, unions.case_types.size());
    return {};
}

auto SemanticAnalyzer::analyze_integer_code(FormId form) -> ErrorOr<NamedCode> {
    using Result = ErrorOr<NamedCode>;

    auto args{operands(form, P::Code, 1)};
    RETURN_IF_ERROR(args);
    auto name{
        forms_.identifier(diagnostics_, sources_, tokens_, args->front(), "integer code name")};
    RETURN_IF_ERROR(name);

    std::optional<PackedIntegerValue> value;
    for (auto child : args->subspan(1)) {
        if (property_keyword(tokens_, forms_, child) != P::Value) {
            return err<Result>(unexpected_child(diagnostics_, tokens_, forms_, child));
        }
        if (value) {
            return err<Result>(duplicate_property(diagnostics_, tokens_, forms_, child));
        }

        ASSIGN_OR_RETURN(value,
                         interpreter_.integer(forms_.children(child)[1], "integer code value"));
    }

    if (!value) {
        return err<Result>(diagnostics_.add<DiagnosticKind::MissingRequiredProperty>(
            forms_.token_span(tokens_, form), P::Value));
    }

    return ok<Result>(NamedCode{*name, *value});
}

auto SemanticAnalyzer::analyze_integer_scalar(TypeId type, FormId form) -> DiagnosticId {
    using Result = DiagnosticId;

    std::optional<BitWidth> bit_width;
    bool signedness{};
    std::optional<PackedIntegerValue> lower;
    std::optional<PackedIntegerValue> upper;
    std::vector<NamedCode> named_codes;
    KeywordMask seen;
    for (auto child : forms_.children(form).subspan(2)) {
        if (forms_.head_keyword(tokens_, child) == P::Code) {
            ASSIGN_OR_RETURN(named_codes.emplace_back(), analyze_integer_code(child));
            continue;
        }

        auto key{unique_property(diagnostics_, tokens_, forms_, child, seen)};
        RETURN_IF_ERROR(key);
        auto const value{forms_.children(child)[1]};
        switch (*key) {
            case P::BitWidth:
                ASSIGN_OR_RETURN(bit_width, width(value, "integer scalar bit width"));
                break;
            case P::Signed:
                ASSIGN_OR_RETURN(signedness, interpreter_.boolean(value, "signed"));
                break;
            case P::Minimum:
                ASSIGN_OR_RETURN(lower, interpreter_.integer(value, "integer minimum"));
                break;
            case P::Maximum:
                ASSIGN_OR_RETURN(upper, interpreter_.integer(value, "integer maximum"));
                break;
            default:
                return unexpected_child(diagnostics_, tokens_, forms_, child);
        }
    }

    auto const span{forms_.token_span(tokens_, form)};
    auto const ctx{"Integer scalar"};
    if (!bit_width && (!lower || !upper)) {
        return diagnostics_
            .add<DiagnosticKind::IntegerScalarRequiresBitWidthOrBothMinimumAndMaximum>(span);
    }

    auto const defaults{integer_range(bit_width ? bit_width->value() : 64U, signedness)};
    auto const minimum_value{lower.value_or(defaults.min)};
    auto const maximum_value{upper.value_or(defaults.max)};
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

    for (auto const& [name, value] : named_codes) {
        auto const code_context{std::format("{} code '{}'", ctx, sources_.strings().view(name))};

        if (!code_names.insert(name).second) {
            return diagnostics_.add<DiagnosticKind::HasDuplicateCode>(span, ctx, name);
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

auto SemanticAnalyzer::analyze_declaration(TypeId type, FormId form, P kind) -> DiagnosticId {
    using Result = DiagnosticId;

    switch (kind) {
        default:
            std::unreachable();
        case P::Enum:
            return analyze_enum(type, form, type, graph_.enums_.enumerator_name.size());
        case P::EnumArray:
            assert(graph_.enum_arrays_.index_type.size() == type.enum_array().value());
            assert(graph_.enum_arrays_.value_type.size() == type.enum_array().value());
            return analyze_enum_array(form);
        case P::FloatingPoint: {
            std::optional<P> value;
            for (auto child : forms_.children(form).subspan(2)) {
                if (property_keyword(tokens_, forms_, child) != P::Format) {
                    return unexpected_child(diagnostics_, tokens_, forms_, child);
                }
                if (value) {
                    return duplicate_property(diagnostics_, tokens_, forms_, child);
                }

                ASSIGN_OR_RETURN(value,
                                 keyword(forms_.children(child)[1],
                                         "floating-point format",
                                         is_schema_float_format));
            }

            if (!value) {
                return diagnostics_.add<DiagnosticKind::MissingRequiredProperty>(
                    forms_.token_span(tokens_, form), P::Format);
            }

            auto const base{*value == P::Ieee754Binary32 ? FloatingPointFormat::Ieee754Binary32
                                                         : FloatingPointFormat::Ieee754Binary64};
            auto& bases{graph_.floating_point_base_types_};
            assert(type.floating_point_scalar().value() == bases.size());
            bases.push_back(TypeId::make_floating_point(base));
            return {};
        }
        case P::IntegerScalar:
            return analyze_integer_scalar(type, form);
        case P::Record:
        case P::PackedRecord:
            return analyze_record(type, form, kind == P::PackedRecord);
        case P::TaggedUnion:
            return analyze_tagged_union(type, form);
        case P::Table:
            return analyze_soa(type, form);
    }
}

auto SemanticAnalyzer::named_type(FormId form, TypeUse use) -> ErrorOr<TypeId> {
    using Result = ErrorOr<TypeId>;

    if (use == TypeUse::operand) {
        auto const token{forms_.token(form)};
        if (form.kind() != FormKind::Symbol) {
            return err<Result>(diagnostics_.add<DiagnosticKind::UnknownLogicalTypeReference>(
                forms_.token_span(tokens_, form), tokens_.text_id(token)));
        }

        if (tokens_.keyword(token) == P::Bool) {
            return ok<Result>(TypeId::make_boolean());
        }
    }

    auto const purpose{use == TypeUse::operand ? "type reference" : "exported type"};
    auto name{forms_.identifier(diagnostics_, sources_, tokens_, form, purpose)};
    RETURN_IF_ERROR(name);
    auto const row{module_lookups_.lookup(tokens_, module_, *name)};
    if (!row || !declaration_types_[*row]) {
        return err<Result>(diagnostics_.add<DiagnosticKind::UnknownLogicalTypeReference>(
            forms_.token_span(tokens_, form), *name));
    }

    return ok<Result>(*declaration_types_[*row]);
}

auto SemanticAnalyzer::claim_cpp_export(FormId form) -> ErrorOr<TypeId> {
    using Result = ErrorOr<TypeId>;
    auto type{named_type(form, TypeUse::export_target)};
    RETURN_IF_ERROR(type);
    if (!assigned_.insert(*type).second) {
        return err<Result>(diagnostics_.add<DiagnosticKind::DuplicateExport>(
            forms_.token_span(tokens_, form), "C++", graph_.name(*type)));
    }
    return type;
}

auto SemanticAnalyzer::analyze_map(ClassifiedForm item) -> DiagnosticId {
    using Result = DiagnosticId;

    auto fields{read_fields(item, 2, is_cpp_map_properties)};
    RETURN_IF_ERROR(fields);

    auto id{claim_cpp_export(fields->positional(0))};
    RETURN_IF_ERROR(id);

    auto spelling{forms_.text_id(diagnostics_, tokens_, fields->positional(1), "C++ spelling")};
    RETURN_IF_ERROR(spelling);
    auto header{optional_string(*fields, P::Header)};
    RETURN_IF_ERROR(header);
    if (*spelling == StringId{} || *header == StringId{}) {
        return diagnostics_.add<DiagnosticKind::InvalidExport>(
            forms_.token_span(tokens_, item.form), "C++", graph_.name(*id));
    }

    requests_.mappings.emplace(*id,
                               cpp::Mapping{*spelling,
                                            header->value_or(StringId{}),
                                            forms_.token_span(tokens_, item.form)});
    return {};
}

auto SemanticAnalyzer::analyze_header(ClassifiedForm item) -> ErrorOr<cpp::HeaderRequest> {
    using Result = ErrorOr<cpp::HeaderRequest>;

    auto fields{read_fields(item, 1, is_cpp_header_properties, is_cpp_header_declarations)};
    RETURN_IF_ERROR(fields);
    auto settings{analyze_header_options(*fields)};
    RETURN_IF_ERROR(settings);

    auto names{fields->references()};
    auto const spaces{fields->declarations()};
    if (!spaces.empty()) {
        auto const body{forms_.children(spaces.front().form)};

        if (!names.empty() || spaces.size() != 1 || body.size() < 3) {
            return err<Result>(diagnostics_.add<DiagnosticKind::InvalidExport>(
                forms_.token_span(tokens_, item.form), "C++", "namespace"));
        }

        ASSIGN_OR_RETURN(settings->namespace_name, analyze_namespace(body[1], settings->header));
        names = body.subspan(2);
    }

    if (names.empty() || sources_.strings().view(settings->header).empty()) {
        return err<Result>(diagnostics_.add<DiagnosticKind::InvalidExport>(
            forms_.token_span(tokens_, item.form), "C++", "header"));
    }

    std::vector<TypeId> members;

    for (auto name : names) {
        auto binding{claim_cpp_export(name)};
        RETURN_IF_ERROR(binding);
        auto const type{*binding};
        if (type.kind() == TypeKind::FloatingPointScalar) {
            return err<Result>(diagnostics_.add<DiagnosticKind::InvalidExport>(
                forms_.token_span(tokens_, name), "C++", graph_.name(type)));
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
    declaration_types_.resize(count);
    for (std::size_t row{}; row < count; ++row) {
        auto const word{module_lookups_.declaration_kind(row)};
        if (!is_type_declaration(word)) {
            continue;
        }

        if (word == P::TaggedUnion) {
            graph_.tagged_unions_.tags.push_back(graph_.register_type(TypeKind::Enumeration));
        }

        declaration_types_[row] = graph_.register_type(type_kind(word));
    }

    for (std::size_t row{}; row < count; ++row) {
        if (!declaration_types_[row]) {
            continue;
        }

        module_ = module_lookups_.owner_module(row);
        auto const type{*declaration_types_[row]};
        auto const index{metadata_row(type)};
        assert(index < graph_.names_[type.kind()].size());
        graph_.names_[type.kind()][index] = module_lookups_.name(row);

        RETURN_IF_ERROR(analyze_declaration(
            type, module_lookups_.declaration_form(row), module_lookups_.declaration_kind(row)));
    }

    RETURN_IF_ERROR(finalize());

    auto const module_count{root_form_spans.size()};
    for (std::uint32_t module_index{}; module_index < module_count; ++module_index) {
        module_ = ModuleId{module_index};
        for (auto form : forms_.ids(root_form_spans[module_index])) {
            auto const word{tokens_.keyword(forms_.token(forms_.children(form).front()))};
            if (word == P::ExportS7) {
                RETURN_IF_ERROR(analyze_s7({form, *word}, exports));
                exprs.add_export_s7(form);
            } else if (word == P::ExportCpp) {
                auto fields{read_fields({form, *word}, 0, nullptr, is_cpp_exports)};
                RETURN_IF_ERROR(fields);

                for (auto const& child : fields->declarations()) {
                    if (child.keyword == P::Map) {
                        RETURN_IF_ERROR(analyze_map(child));
                    } else if (child.keyword == P::Post) {
                        auto post{read_fields(child, 2)};
                        RETURN_IF_ERROR(post);
                        auto target{named_type(post->positional(0), TypeUse::export_target)};
                        RETURN_IF_ERROR(target);
                        if (target->kind() != TypeKind::Record &&
                            target->kind() != TypeKind::IntegerScalar &&
                            target->kind() != TypeKind::TaggedUnion) {
                            return diagnostics_.add<DiagnosticKind::InvalidExport>(
                                forms_.token_span(tokens_, child.form),
                                "C++",
                                graph_.name(*target));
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
                        ASSIGN_OR_RETURN(requests_.headers.emplace_back(), analyze_header(child));
                    }
                }

                exprs.add_export_cpp(form);
            }
        }
    }

    return {};
}

}
