#include "interpreter.h"
#include "property.h"
#include "semantic_columns.h"
#include <ioj/require.h>

#include <lispb/diagnostics.h>
#include <lispb/enums.h>
#include <lispb/error_or.h>
#include <lispb/expr_id.h>
#include <lispb/exprs.h>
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
#include <lispb/strings.h>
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
#include <string_view>
#include <utility>
#include <vector>

namespace lispb {
using P = LanguageKeyword;

auto Interpreter::operands(FormId form, P kind, std::size_t required)
    -> ErrorOr<std::span<FormId const>> {
    using Result = ErrorOr<std::span<FormId const>>;
    auto const args{forms_.children(form).subspan(1)};
    if (args.size() < required) {
        return err<Result>(diagnostics_.add<DiagnosticKind::PositionalCount>(
            forms_.token_span(tokens_, form), kind, required));
    }

    return ok<Result>(args);
}

auto Interpreter::keyword(FormId form, std::string_view purpose, bool (*allowed)(P) noexcept)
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

auto Interpreter::enum_helpers(FormId list) -> ErrorOr<std::vector<P>> {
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

auto Interpreter::width(FormId form, std::string_view purpose) -> ErrorOr<BitWidth> {
    using Result = ErrorOr<BitWidth>;

    auto value{bounded_integer(form, purpose)};
    RETURN_IF_ERROR(value);
    if (*value < 1 || *value > 64) {
        return err<Result>(diagnostics_.add<DiagnosticKind::MustBeInTheRangeGot>(
            forms_.span(tokens_, form), purpose, 1, 64, *value));
    }

    return ok<Result>(BitWidth{static_cast<std::uint8_t>(*value)});
}

auto Interpreter::string_list(FormId form, LanguageKeyword key) -> ErrorOr<std::vector<StringId>> {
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
                         identifiers ? forms_.identifier(diagnostics_, tokens_, child, purpose)
                                     : forms_.text_id(diagnostics_, tokens_, child, purpose));
    }

    return ok<Result>(std::move(result));
}

auto Interpreter::analyze_initializer(FormId form) -> ErrorOr<Initializer> {
    using Result = ErrorOr<Initializer>;

    auto& values{graph.records_.initializer_values};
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

    auto id_result{eval(form)};
    RETURN_IF_ERROR(id_result);

    auto const id{exprs.get_value(*id_result)};
    switch (id.kind()) {
        case ExprKind::IntegerLiteral:
            return ok<Result>(add(InitializerKind::integer, values.integers, exprs.integer(id)));
        case ExprKind::Float32Literal:
            return ok<Result>(
                add(InitializerKind::float32, values.float32_values, exprs.float32(id)));
        case ExprKind::Float64Literal:
            return ok<Result>(
                add(InitializerKind::float64, values.float64_values, exprs.float64(id)));
        case ExprKind::BooleanLiteral:
            return ok<Result>(Initializer{InitializerKind::boolean,
                                          static_cast<std::uint32_t>(exprs.boolean(id))});
        case ExprKind::Syntax:
            if (auto const quoted{exprs.quoted(id)};
                quoted.kind() == FormKind::Symbol &&
                tokens_.keyword(forms_.token(quoted)) == P::Default) {
                return ok<Result>(Initializer{InitializerKind::type_default});
            }

            break;
        case ExprKind::Macro:
        case ExprKind::ExportCpp:
        case ExprKind::ExportS7:
        case ExprKind::StringLiteral:
        case ExprKind::Type:
            break;
    }

    return err<Result>(diagnostics_.add<DiagnosticKind::ExpectedAScalarInitializerOrCppExpression>(
        forms_.token_span(tokens_, form)));
}

auto Interpreter::analyze_column(FormId form) -> DiagnosticId {
    using Result = DiagnosticId;

    auto args{operands(form, P::Column, 2)};
    RETURN_IF_ERROR(args);
    auto name{forms_.identifier(diagnostics_, tokens_, (*args)[0], "column name")};
    RETURN_IF_ERROR(name);
    auto type{named_type((*args)[1])};
    RETURN_IF_ERROR(type);

    auto& soas{graph.soas_};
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
                    forms_.identifier(diagnostics_, tokens_, value, "equivalent-member"));
                break;
            case P::EquivalentAccessor:
                ASSIGN_OR_RETURN(soas.column_equivalent_accessor[column],
                                 boolean(value, "equivalent-accessor"));
                break;
            default:
                return unexpected_child(diagnostics_, tokens_, forms_, child);
        }
    }

    return {};
}

auto Interpreter::analyze_soa(TypeId record_id, FormId form) -> DiagnosticId {
    using Result = DiagnosticId;

    auto& soas{graph.soas_};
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

auto Interpreter::analyze_enumerator(TypeId owner, FormId form, std::size_t start) -> DiagnosticId {
    using Result = DiagnosticId;

    auto const is_case{owner.kind() == TypeKind::TaggedUnion};
    auto args{operands(form, is_case ? P::Case : P::Value, 1)};
    RETURN_IF_ERROR(args);

    auto& enums{graph.enums_};
    auto const id{enums.append_enumerator()};
    ASSIGN_OR_RETURN(enums.enumerator_name[id],
                     forms_.identifier(diagnostics_, tokens_, args->front(), "enumerator name"));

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

        graph.tagged_unions_.case_types.push_back(payload);
    }

    KeywordMask seen;
    for (auto child : properties) {
        auto key{unique_property(diagnostics_, tokens_, forms_, child, seen)};
        RETURN_IF_ERROR(key);
        auto const value{forms_.children(child)[1]};
        switch (*key) {
            case P::Value:
                ASSIGN_OR_RETURN(enums.enumerator_code[id], integer(value, "enum value"));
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
                                    diagnostics_.strings().view(graph.name(owner)),
                                    diagnostics_.strings().view(enums.enumerator_name[id]),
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
                std::format("{} '{}'", kind, diagnostics_.strings().view(graph.name(owner))),
                enums.enumerator_name[id]);
        } else {
            enums.enumerator_code[id] = SignedMagnitude{previous.magnitude + 1};
        }
    }

    return {};
}

auto Interpreter::analyze_enum_array(FormId form) -> DiagnosticId {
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

    auto& arrays{graph.enum_arrays_};
    arrays.index_type.push_back(*index_type);
    arrays.value_type.push_back(*value_type);
    return {};
}

auto Interpreter::analyze_enum(TypeId record_id, FormId form, TypeId owner, std::size_t start)
    -> DiagnosticId {
    using Result = DiagnosticId;

    assert(record_id.kind() == TypeKind::Enumeration);
    auto& enums{graph.enums_};
    auto const row{record_id.enumeration().value()};
    auto const tag{owner.kind() == TypeKind::TaggedUnion};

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
                auto const text{diagnostics_.strings().view(*description)};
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
                ASSIGN_OR_RETURN(enums.enum_array[row], boolean(value, "enum-array"));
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

auto Interpreter::analyze_record_member(TypeId owner, FormId form, bool packed) -> DiagnosticId {
    using Result = DiagnosticId;

    auto args{operands(form, P::Member, 2)};
    RETURN_IF_ERROR(args);
    auto name{forms_.identifier(diagnostics_, tokens_, (*args)[0], "record member name")};
    RETURN_IF_ERROR(name);
    auto type{named_type((*args)[1])};
    RETURN_IF_ERROR(type);

    auto& records{graph.records_};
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
        ASSIGN_OR_RETURN(records.member_accessor_key[member],
                         forms_.identifier(diagnostics_, tokens_, parts[1], "accessor enumerator"));
    }

    return {};
}

auto Interpreter::analyze_record(TypeId record_id, FormId form, bool packed) -> DiagnosticId {
    using Result = DiagnosticId;

    auto& records{graph.records_};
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
                auto number{integer(value, purpose)};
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
                                 boolean(value, "generate-member-names"));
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

auto Interpreter::tag_name(FormId form) -> ErrorOr<StringId> {
    using Result = ErrorOr<StringId>;

    for (auto child : forms_.children(form).subspan(2)) {
        if (forms_.head_keyword(tokens_, child) != P::Tag) {
            continue;
        }

        auto const args{operands(child, P::Tag, 1)};
        RETURN_IF_ERROR(args);
        return forms_.identifier(diagnostics_, tokens_, args->front(), "enum name");
    }

    return err<Result>(
        diagnostics_.add<DiagnosticKind::ExpectedForm>(forms_.token_span(tokens_, form), P::Tag));
}

auto Interpreter::analyze_tagged_union(TypeId id, FormId form) -> DiagnosticId {
    using Result = DiagnosticId;

    auto& unions{graph.tagged_unions_};
    auto const case_start{unions.case_types.size()};
    auto const start{graph.enums_.enumerator_name.size()};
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

    assert(tag_form.is_valid());

    if (case_start == unions.case_types.size()) {
        return diagnostics_.add<DiagnosticKind::TaggedUnionRequiresAtLeastOneCase>(
            forms_.token_span(tokens_, form));
    }

    auto const row{id.tagged_union().value()};
    RETURN_IF_ERROR(analyze_enum(unions.tags[row], tag_form, id, start));
    unions.case_ranges[row] = declaration_range(case_start, unions.case_types.size());
    return {};
}

auto Interpreter::analyze_integer_code(FormId form) -> ErrorOr<NamedCode> {
    using Result = ErrorOr<NamedCode>;

    auto args{operands(form, P::Code, 1)};
    RETURN_IF_ERROR(args);
    auto name{forms_.identifier(diagnostics_, tokens_, args->front(), "integer code name")};
    RETURN_IF_ERROR(name);

    std::optional<PackedIntegerValue> value;
    for (auto child : args->subspan(1)) {
        if (property_keyword(tokens_, forms_, child) != P::Value) {
            return err<Result>(unexpected_child(diagnostics_, tokens_, forms_, child));
        }
        if (value) {
            return err<Result>(duplicate_property(diagnostics_, tokens_, forms_, child));
        }

        ASSIGN_OR_RETURN(value, integer(forms_.children(child)[1], "integer code value"));
    }

    if (!value) {
        return err<Result>(diagnostics_.add<DiagnosticKind::MissingRequiredProperty>(
            forms_.token_span(tokens_, form), P::Value));
    }

    return ok<Result>(NamedCode{*name, *value});
}

auto Interpreter::analyze_integer_scalar(TypeId type, FormId form) -> DiagnosticId {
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
                ASSIGN_OR_RETURN(signedness, boolean(value, "signed"));
                break;
            case P::Minimum:
                ASSIGN_OR_RETURN(lower, integer(value, "integer minimum"));
                break;
            case P::Maximum:
                ASSIGN_OR_RETURN(upper, integer(value, "integer maximum"));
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
        auto const code_context{
            std::format("{} code '{}'", ctx, diagnostics_.strings().view(name))};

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
    auto& domains{graph.integer_scalars_};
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

auto Interpreter::analyze_floating_point(TypeId type, FormId form) -> DiagnosticId {
    using Result = DiagnosticId;

    std::optional<P> value;
    for (auto child : forms_.children(form).subspan(2)) {
        if (property_keyword(tokens_, forms_, child) != P::Format) {
            return unexpected_child(diagnostics_, tokens_, forms_, child);
        }

        if (value) {
            return duplicate_property(diagnostics_, tokens_, forms_, child);
        }

        ASSIGN_OR_RETURN(
            value,
            keyword(forms_.children(child)[1], "floating-point format", is_schema_float_format));
    }

    if (!value) {
        return diagnostics_.add<DiagnosticKind::MissingRequiredProperty>(
            forms_.token_span(tokens_, form), P::Format);
    }

    auto const base{*value == P::Ieee754Binary32 ? FloatingPointFormat::Ieee754Binary32
                                                 : FloatingPointFormat::Ieee754Binary64};
    auto& bases{graph.floating_point_base_types_};
    ioj::require(type.floating_point_scalar().value() == bases.size(),
                 "Floating-point scalars must be built in registration order");
    bases.push_back(TypeId::make_floating_point(base));
    return {};
}

auto Interpreter::named_type(FormId form, TypeUse use) -> ErrorOr<TypeId> {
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
    auto name{forms_.identifier(diagnostics_, tokens_, form, purpose)};
    RETURN_IF_ERROR(name);
    auto const row{module_lookups_.lookup(tokens_, module_, *name)};
    if (!row || !declaration_types_[*row]) {
        return err<Result>(diagnostics_.add<DiagnosticKind::UnknownLogicalTypeReference>(
            forms_.token_span(tokens_, form), *name));
    }

    return ok<Result>(*declaration_types_[*row]);
}

}
