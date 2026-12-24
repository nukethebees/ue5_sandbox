#include "s7_export.h"

#include "interpreter.h"
#include "property.h"
#include "semantic_columns.h"

#include <lispb/diagnostics.h>
#include <lispb/enum_arrays.h>
#include <lispb/enums.h>
#include <lispb/error_or.h>
#include <lispb/expr_id.h>
#include <lispb/exprs.h>
#include <lispb/form_id.h>
#include <lispb/forms.h>
#include <lispb/indices.h>
#include <lispb/initializer.h>
#include <lispb/language_keyword.h>
#include <lispb/packed_integer_value.h>
#include <lispb/records.h>
#include <lispb/s7_field_flags.h>
#include <lispb/semantic_range.h>
#include <lispb/signed_magnitude.h>
#include <lispb/strings.h>
#include <lispb/syntax_indices.h>
#include <lispb/tokens.h>
#include <lispb/type_graph.h>
#include <lispb/type_id.h>

#include <algorithm>
#include <cmath>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <format>
#include <iterator>
#include <optional>
#include <ranges>
#include <set>
#include <span>
#include <string>
#include <string_view>

namespace lispb {
using P = LanguageKeyword;

auto S7Exports::find(TypeId type) const -> std::optional<std::uint32_t> {
    auto const it{std::ranges::find(types, type)};
    if (it == types.end()) {
        return std::nullopt;
    }
    return static_cast<std::uint32_t>(it - types.begin());
}

static auto validate_enum_array_keys(Diagnostics& diagnostics,
                                     TypeGraph const& graph,
                                     TypeId enumeration) -> DiagnosticId {
    auto const& enums{graph.enums()};
    auto const values{enums.values(enumeration)};
    for (auto value : values) {
        auto const name{enums.spelling(value)};
        auto const key{diagnostics.strings().view(name)};
        if (key.empty() ||
            key.find_first_not_of(
                "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_.?!") !=
                std::string_view::npos) {
            return diagnostics.add<DiagnosticKind::InvalidS7FieldName>({}, name);
        }

        auto const previous{std::views::iota(values.front(), value)};
        if (std::ranges::contains(
                previous, name, [&](std::uint32_t prior) { return enums.spelling(prior); })) {
            return diagnostics.add<DiagnosticKind::DuplicateS7FieldName>({}, name);
        }
    }

    return {};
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

static auto bound_exceeds(InitializerValues const& bounds, Initializer minimum, Initializer maximum)
    -> bool {
    if (minimum.kind == InitializerKind::integer) {
        auto const value{bounds.integers[minimum.index]};
        return maximum.kind == InitializerKind::integer
                 ? value > bounds.integers[maximum.index]
                 : compare_integer_to_float(value, bounds.float64_values[maximum.index]) > 0;
    }

    auto const value{bounds.float64_values[minimum.index]};
    return maximum.kind == InitializerKind::float64
             ? value > bounds.float64_values[maximum.index]
             : compare_integer_to_float(bounds.integers[maximum.index], value) < 0;
}

static auto bind_s7_field(Diagnostics& diagnostics,
                          Tokens const& tokens,
                          Forms const& forms,
                          FormId form,
                          Interpreter& interpreter,
                          S7Exports& exports,
                          std::size_t start) -> DiagnosticId {
    using Result = DiagnosticId;

    auto args{operands(diagnostics, tokens, forms, form, P::Field, 1)};
    RETURN_IF_ERROR(args);
    auto name{forms.identifier(diagnostics, tokens, args->front(), "S7 field")};
    RETURN_IF_ERROR(name);

    auto const& records{interpreter.graph.records()};
    auto const members{records.members(exports.types.back())};
    auto const member{std::ranges::find(
        members, *name, [&](std::uint32_t id) { return records.member_name[id]; })};
    if (member == members.end()) {
        return diagnostics.add<DiagnosticKind::InvalidS7FieldName>(forms.token_span(tokens, form),
                                                                   *name);
    }

    auto bound = [&](FormId operand) -> ErrorOr<Initializer> {
        using Result = ErrorOr<Initializer>;

        auto id_result{interpreter.eval(operand)};
        RETURN_IF_ERROR(id_result);

        auto const id{interpreter.exprs.get_value(*id_result)};
        if (interpreter.exprs.is_float(id)) {
            auto& values{exports.bounds.float64_values};
            auto const index{static_cast<std::uint32_t>(values.size())};
            values.push_back(interpreter.exprs.float_as_double(id));
            return ok<Result>(Initializer{InitializerKind::float64, index});
        }

        if (id.kind() != ExprKind::IntegerLiteral) {
            return err<Result>(diagnostics.add<DiagnosticKind::ExpectedANumericBound>(
                forms.token_span(tokens, operand)));
        }

        auto const integer{interpreter.exprs.integer(id)};
        if (integer.negative && !packed_integer_fits(integer, 64, true)) {
            return err<Result>(
                diagnostics.add<DiagnosticKind::S7IntegerBoundIsBelowTheSigned64BitRange>(
                    forms.token_span(tokens, operand)));
        }

        auto& values{exports.bounds.integers};
        auto const index{static_cast<std::uint32_t>(values.size())};
        values.push_back(integer);
        return ok<Result>(Initializer{InitializerKind::integer, index});
    };

    S7FieldFlags flags{};
    Initializer minimum;
    Initializer maximum;
    KeywordMask seen;
    for (auto child : args->subspan(1)) {
        auto key{unique_property(diagnostics, tokens, forms, child, seen)};
        RETURN_IF_ERROR(key);
        auto const value{forms.children(child)[1]};
        bool flag{};
        switch (*key) {
            case P::Minimum:
                ASSIGN_OR_RETURN(minimum, bound(value));
                break;
            case P::Maximum:
                ASSIGN_OR_RETURN(maximum, bound(value));
                break;
            case P::Positive:
                ASSIGN_OR_RETURN(flag, interpreter.boolean(value, "positive"));
                flags.set_positive(flag);
                break;
            case P::Nonnegative:
                ASSIGN_OR_RETURN(flag, interpreter.boolean(value, "nonnegative"));
                flags.set_nonnegative(flag);
                break;
            case P::Finite:
                ASSIGN_OR_RETURN(flag, interpreter.boolean(value, "finite"));
                flags.set_finite(flag);
                break;
            case P::AllowNone:
                ASSIGN_OR_RETURN(flag, interpreter.boolean(value, "allow-none"));
                flags.set_allow_none(flag);
                break;
            default:
                return unexpected_child(diagnostics, tokens, forms, child);
        }
    }

    auto const has_minimum{minimum.kind != InitializerKind::absent};
    auto const has_maximum{maximum.kind != InitializerKind::absent};
    if (!has_minimum && !has_maximum && flags == S7FieldFlags{}) {
        return {};
    }
    if (has_minimum && has_maximum && bound_exceeds(exports.bounds, minimum, maximum)) {
        return diagnostics.add<DiagnosticKind::S7FieldMinimumExceedsMaximum>(
            forms.token_span(tokens, form));
    }

    if (std::ranges::contains(std::span{exports.field_member}.subspan(start), *member)) {
        return diagnostics.add<DiagnosticKind::DuplicateS7FieldName>(forms.token_span(tokens, form),
                                                                     *name);
    }

    exports.field_member.push_back(*member);
    exports.field_flags.push_back(flags);
    exports.field_minimum.push_back(minimum);
    exports.field_maximum.push_back(maximum);
    return {};
}

static auto bind_s7_type(Diagnostics& diagnostics,
                         Tokens const& tokens,
                         Forms const& forms,
                         ModuleId module,
                         FormId form,
                         Interpreter& interpreter,
                         S7Exports& exports) -> DiagnosticId {
    using Result = DiagnosticId;
    auto const list{form.kind() == FormKind::List};
    auto const children{list ? forms.children(form) : std::span<FormId const>{}};
    if (list && children.empty()) {
        return diagnostics.add<DiagnosticKind::NestedDeclarationMustBeginWithASymbol>(
            forms.token_span(tokens, form));
    }

    auto type{interpreter.named_type(
        module, list ? children.front() : form, Interpreter::TypeUse::export_target)};
    RETURN_IF_ERROR(type);
    auto const& graph{interpreter.graph};
    auto const array{type->kind() == TypeKind::EnumArray};
    if (!array &&
        (type->kind() != TypeKind::Record || graph.records().packed[type->record().value()])) {
        return diagnostics.add<DiagnosticKind::InvalidExport>(
            forms.token_span(tokens, form), "S7", graph.name(*type));
    }
    if (exports.find(*type)) {
        return diagnostics.add<DiagnosticKind::DuplicateExport>(
            forms.token_span(tokens, form), "S7", graph.name(*type));
    }
    if (array) {
        RETURN_IF_ERROR(validate_enum_array_keys(
            diagnostics, graph, graph.enum_arrays().index_type[type->enum_array().value()]));
    }

    auto const start{exports.field_member.size()};
    auto const row{static_cast<std::uint32_t>(exports.types.size())};
    exports.types.push_back(*type);
    detail::append_defaults(exports.flags, exports.reader_includes);
    if (list) {
        KeywordMask seen;
        for (auto child : children.subspan(1)) {
            if (array) {
                return unexpected_child(diagnostics, tokens, forms, child);
            }
            if (forms.head_keyword(tokens, child) == P::Field) {
                RETURN_IF_ERROR(
                    bind_s7_field(diagnostics, tokens, forms, child, interpreter, exports, start));
                continue;
            }

            auto key{unique_property(diagnostics, tokens, forms, child, seen)};
            RETURN_IF_ERROR(key);
            auto const operand{forms.children(child)[1]};
            switch (*key) {
                case P::Form: {
                    auto id_result{interpreter.eval(operand)};
                    RETURN_IF_ERROR(id_result);

                    auto const value{interpreter.exprs.get_value(*id_result)};
                    if (value.kind() != ExprKind::Syntax) {
                        return diagnostics.add<DiagnosticKind::UnknownKeyword>(
                            forms.token_span(tokens, operand),
                            "S7 form",
                            tokens.text_id(forms.token(operand)));
                    }

                    auto style{keyword(diagnostics,
                                       tokens,
                                       forms,
                                       interpreter.exprs.quoted(value),
                                       "S7 form",
                                       is_s7_form)};
                    RETURN_IF_ERROR(style);
                    exports.flags[row].set_positional(*style == P::Positional);
                    break;
                }
                case P::ReaderIncludes: {
                    auto includes{string_list(diagnostics, tokens, forms, operand, *key)};
                    RETURN_IF_ERROR(includes);
                    exports.reader_includes.set(row, *includes);
                    break;
                }
                default:
                    return unexpected_child(diagnostics, tokens, forms, child);
            }
        }
    }

    exports.field_ranges.push_back(declaration_range(start, exports.field_member.size()));
    return {};
}

auto analyze_s7(Diagnostics& diagnostics,
                Tokens const& tokens,
                Forms const& forms,
                ModuleId module,
                FormId form,
                Interpreter& interpreter,
                S7Exports& exports) -> DiagnosticId {
    using Result = DiagnosticId;

    for (auto request : forms.children(form).subspan(1)) {
        auto const head{forms.head_keyword(tokens, request)};
        if (head != P::Constructors && head != P::Readers) {
            return unexpected_child(diagnostics, tokens, forms, request);
        }

        auto const constructors{head == P::Constructors};
        auto args{operands(diagnostics, tokens, forms, request, *head, constructors ? 2u : 1u)};
        RETURN_IF_ERROR(args);
        auto entries{*args};
        if (constructors) {
            auto path{forms.text_id(diagnostics, tokens, entries.front(), "constructors path")};
            RETURN_IF_ERROR(path);
            if (!path->value) {
                return diagnostics.add<DiagnosticKind::MustNotBeEmpty>(
                    forms.token_span(tokens, entries.front()), "constructors path");
            }

            exports.constructor_paths.push_back(*path);
            entries = entries.subspan(1);
        }

        auto const start{exports.types.size()};
        for (auto entry : entries) {
            RETURN_IF_ERROR(
                bind_s7_type(diagnostics, tokens, forms, module, entry, interpreter, exports));
        }

        if (constructors) {
            exports.constructor_ranges.push_back(declaration_range(start, exports.types.size()));
        }
    }
    return {};
}

auto scheme_constructors(Diagnostics& diagnostics,
                         TypeGraph const& graph,
                         S7Exports const& exports,
                         ioj::IndexSpan range,
                         std::set<StringId>& tags) -> ErrorOr<std::string> {
    using Result = ErrorOr<std::string>;

    auto const text{[&](StringId id) { return std::string{diagnostics.strings().view(id)}; }};
    std::string names;
    std::string source;
    auto const& records{graph.records()};
    constexpr std::string_view reserved[]{"ioj-constructor",
                                          "ioj-register-record",
                                          "ioj-logic-record",
                                          "vector",
                                          "vector-ref",
                                          "copy-with",
                                          "record-ref",
                                          "record-set!",
                                          "deep-copy",
                                          "import",
                                          "export"};

    auto const end{range.end()};
    for (auto row{range.start()}; row < end; ++row) {
        auto const type{exports.types[row]};
        auto const name{graph.name(type)};
        auto const tag{text(name)};
        if (!tags.insert(name).second) {
            return err<Result>(diagnostics.add<DiagnosticKind::DuplicateS7RecordTag>({}, tag));
        }

        if (std::ranges::contains(reserved, tag)) {
            return err<Result>(diagnostics.add<DiagnosticKind::DuplicateS7RecordFunction>({}, tag));
        }

        std::string fields;
        auto const append_key = [&](std::string const& key) {
            std::format_to(std::back_inserter(fields), "{}:{}", fields.empty() ? "" : " ", key);
        };

        if (type.kind() == TypeKind::EnumArray) {
            for (auto value :
                 graph.enums().values(graph.enum_arrays().index_type[type.enum_array().value()])) {
                append_key(text(graph.enums().spelling(value)));
            }
        } else {
            auto const parameters{records.constructor_members[type.record().value()]};
            if (!std::ranges::equal(parameters, records.members(type))) {
                return err<Result>(diagnostics.add<DiagnosticKind::UnsupportedS7Constructor>(
                    {}, text(graph.name(type))));
            }
            for (auto member : parameters) {
                append_key(text(records.member_name[member]));
            }
        }

        names += " " + tag;
        source += std::format("(define {} (ioj-constructor :{} #({}) {}))\n",
                              tag,
                              tag,
                              fields,
                              exports.flags[row].positional() ? "#t" : "#f");
    }

    return ok<Result>(";; Generated by LispB. Do not edit.\n"
                      "(import \"Libraries/records.scm\" ioj-constructor)\n\n"
                      "(export" +
                      names + ")\n\n" + source);
}

}
