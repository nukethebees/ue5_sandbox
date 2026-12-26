#include "cpp_requests.h"
#include "interpreter.h"
#include "property.h"
#include "s7_export.h"
#include "semantic_columns.h"

#include <lispb/diagnostics.h>
#include <lispb/error_or.h>
#include <lispb/expr_id.h>
#include <lispb/exprs.h>
#include <lispb/form_id.h>
#include <lispb/forms.h>
#include <lispb/indices.h>
#include <lispb/initializer.h>
#include <lispb/language_keyword.h>
#include <lispb/packed_integer_value.h>
#include <lispb/s7_field_flags.h>
#include <lispb/semantic_range.h>
#include <lispb/signed_magnitude.h>
#include <lispb/strings.h>
#include <lispb/tokens.h>
#include <lispb/type_graph.h>
#include <lispb/type_id.h>

#include <algorithm>
#include <bit>
#include <cmath>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <ranges>
#include <span>
#include <string_view>
#include <vector>

namespace lispb {
using P = LanguageKeyword;

auto Interpreter::cpp_lines(FormId value, LanguageKeyword key) -> ErrorOr<std::vector<StringId>> {
    using Result = ErrorOr<std::vector<StringId>>;

    if (value.kind() != FormKind::RawLiteral) {
        return string_list(value, key);
    }

    auto const token{forms_.token(value)};
    if (tokens_.keyword(token) != P::Cpp) {
        return err<Result>(diagnostics_.add<DiagnosticKind::RequiresACppRawLiteralGot>(
            forms_.token_span(tokens_, value), key, tokens_.tag(diagnostics_.strings(), token)));
    }

    auto const text{tokens_.text_id(token)};
    if (text == StringId{}) {
        return ok<Result>(std::vector<StringId>{});
    }

    return ok<Result>(std::vector<StringId>{text});
}

auto Interpreter::analyze_namespace(FormId form, StringId header_path) -> ErrorOr<StringId> {
    using Result = ErrorOr<StringId>;
    auto name{forms_.text_id(diagnostics_, tokens_, form, "namespace")};
    RETURN_IF_ERROR(name);
    if (!name->value) {
        return err<Result>(diagnostics_.add<DiagnosticKind::MustNotBeEmpty>(
            forms_.token_span(tokens_, form),
            std::format("Module '{}' namespace", diagnostics_.strings().view(header_path))));
    }
    return name;
}

auto Interpreter::claim_cpp_export(FormId form) -> ErrorOr<TypeId> {
    using Result = ErrorOr<TypeId>;
    auto type{named_type(form, TypeUse::export_target)};
    RETURN_IF_ERROR(type);
    if (!assigned_.insert(*type).second) {
        return err<Result>(diagnostics_.add<DiagnosticKind::DuplicateExport>(
            forms_.token_span(tokens_, form), "C++", graph.name(*type)));
    }
    return type;
}

auto Interpreter::analyze_map(FormId form) -> DiagnosticId {
    using Result = DiagnosticId;

    auto args{operands(form, P::Map, 2)};
    RETURN_IF_ERROR(args);
    auto id{claim_cpp_export((*args)[0])};
    RETURN_IF_ERROR(id);
    auto spelling{forms_.text_id(diagnostics_, tokens_, (*args)[1], "C++ spelling")};
    RETURN_IF_ERROR(spelling);

    std::optional<StringId> header;
    std::size_t alignment{};
    KeywordMask seen;
    for (auto child : args->subspan(2)) {
        auto const key{unique_property(diagnostics_, tokens_, forms_, child, seen)};
        RETURN_IF_ERROR(key);
        auto const value{forms_.children(child)[1]};
        switch (*key) {
            case P::Header:
                ASSIGN_OR_RETURN(header, forms_.text_id(diagnostics_, tokens_, value, "header"));
                break;
            case P::Alignment: {
                auto const bytes{bounded_integer(value, "mapped record alignment")};
                RETURN_IF_ERROR(bytes);
                if (*bytes <= 0 || !std::has_single_bit(static_cast<unsigned>(*bytes))) {
                    return diagnostics_.add<DiagnosticKind::InvalidMappedAlignment>(
                        forms_.span(tokens_, value),
                        graph.name(*id),
                        "expected a positive power of two");
                }

                alignment = static_cast<std::size_t>(*bytes);
                break;
            }
            default:
                return unexpected_child(diagnostics_, tokens_, forms_, child);
        }
    }

    auto const span{forms_.token_span(tokens_, form)};
    if (*spelling == StringId{} || header == StringId{}) {
        return diagnostics_.add<DiagnosticKind::InvalidExport>(span, "C++", graph.name(*id));
    }

    requests.mappings.emplace(
        *id, cpp::Mapping{*spelling, header.value_or(StringId{}), span, alignment});
    return {};
}

auto Interpreter::analyze_header(FormId form) -> DiagnosticId {
    using Result = DiagnosticId;

    auto args{operands(form, P::Header, 1)};
    RETURN_IF_ERROR(args);
    auto& request{requests.headers.emplace_back()};
    auto& file{request.file};
    ASSIGN_OR_RETURN(file.header,
                     forms_.text_id(diagnostics_, tokens_, args->front(), "header path"));

    auto const append = [&](FormId name) -> DiagnosticId {
        auto binding{claim_cpp_export(name)};
        RETURN_IF_ERROR(binding);
        auto const type{*binding};
        if (type.kind() == TypeKind::FloatingPointScalar) {
            return diagnostics_.add<DiagnosticKind::InvalidExport>(
                forms_.token_span(tokens_, name), "C++", graph.name(type));
        }

        if (type.kind() == TypeKind::TaggedUnion) {
            request.declarations.push_back(graph.tagged_unions_.tags[type.tagged_union().value()]);
        }
        request.declarations.push_back(type);
        return {};
    };

    auto const span{forms_.token_span(tokens_, form)};
    KeywordMask seen;
    for (auto child : args->subspan(1)) {
        if (is_leaf(child.kind())) {
            if (file.namespace_name.value) {
                return diagnostics_.add<DiagnosticKind::InvalidExport>(span, "C++", "namespace");
            }

            RETURN_IF_ERROR(append(child));
            continue;
        }

        if (forms_.head_keyword(tokens_, child) == P::Namespace) {
            auto const body{forms_.children(child)};
            if (!request.declarations.empty() || body.size() < 3) {
                return diagnostics_.add<DiagnosticKind::InvalidExport>(span, "C++", "namespace");
            }

            ASSIGN_OR_RETURN(file.namespace_name, analyze_namespace(body[1], file.header));
            for (auto name : body.subspan(2)) {
                RETURN_IF_ERROR(append(name));
            }
            continue;
        }

        auto key{unique_property(diagnostics_, tokens_, forms_, child, seen)};
        RETURN_IF_ERROR(key);
        if (*key != P::Prelude && *key != P::Epilogue) {
            return unexpected_child(diagnostics_, tokens_, forms_, child);
        }

        auto& lines{*key == P::Prelude ? file.prelude_lines : file.epilogue_lines};
        ASSIGN_OR_RETURN(lines, cpp_lines(forms_.children(child)[1], *key));
    }

    if (request.declarations.empty() || !file.header.value) {
        return diagnostics_.add<DiagnosticKind::InvalidExport>(span, "C++", "header");
    }

    return {};
}

auto Interpreter::analyze_post(FormId form) -> DiagnosticId {
    using Result = DiagnosticId;

    auto args{operands(form, P::Post, 2)};
    RETURN_IF_ERROR(args);
    if (args->size() > 2) {
        return unexpected_child(diagnostics_, tokens_, forms_, (*args)[2]);
    }

    auto target{named_type((*args)[0], TypeUse::export_target)};
    RETURN_IF_ERROR(target);
    if (target->kind() != TypeKind::Record && target->kind() != TypeKind::IntegerScalar &&
        target->kind() != TypeKind::TaggedUnion) {
        return diagnostics_.add<DiagnosticKind::InvalidExport>(
            forms_.token_span(tokens_, form), "C++", graph.name(*target));
    }

    auto const fragment{(*args)[1]};
    auto const token{forms_.token(fragment)};
    if (fragment.kind() != FormKind::RawLiteral || tokens_.keyword(token) != P::Cpp) {
        return diagnostics_.add<DiagnosticKind::RequiresACppRawLiteralGot>(
            forms_.token_span(tokens_, fragment),
            P::Post,
            tokens_.tag(diagnostics_.strings(), token));
    }

    requests.post_targets.push_back(*target);
    requests.post_fragments.push_back(tokens_.text_id(token));
    return {};
}
auto Interpreter::validate_enum_array_keys(TypeId enumeration) -> DiagnosticId {
    auto const& enums{graph.enums_};
    auto const values{enums.values(enumeration)};
    for (auto value : values) {
        auto const name{enums.spelling(value)};
        auto const key{diagnostics_.strings().view(name)};
        if (key.empty() ||
            key.find_first_not_of(
                "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_.?!") !=
                std::string_view::npos) {
            return diagnostics_.add<DiagnosticKind::InvalidS7FieldName>({}, name);
        }

        auto const previous{std::views::iota(values.front(), value)};
        if (std::ranges::contains(
                previous, name, [&](std::uint32_t prior) { return enums.spelling(prior); })) {
            return diagnostics_.add<DiagnosticKind::DuplicateS7FieldName>({}, name);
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

auto Interpreter::bind_s7_field(FormId form, std::size_t start) -> DiagnosticId {
    using Result = DiagnosticId;

    auto args{operands(form, P::Field, 1)};
    RETURN_IF_ERROR(args);
    auto name{forms_.identifier(diagnostics_, tokens_, args->front(), "S7 field")};
    RETURN_IF_ERROR(name);

    auto const& records{graph.records_};
    auto const members{records.members(exports.types.back())};
    auto const member{std::ranges::find(
        members, *name, [&](std::uint32_t id) { return records.member_name[id]; })};
    if (member == members.end()) {
        return diagnostics_.add<DiagnosticKind::InvalidS7FieldName>(
            forms_.token_span(tokens_, form), *name);
    }

    auto bound = [&](FormId operand) -> ErrorOr<Initializer> {
        using Result = ErrorOr<Initializer>;

        auto id_result{eval(operand)};
        RETURN_IF_ERROR(id_result);

        auto const id{exprs.get_value(*id_result)};
        if (exprs.is_float(id)) {
            auto& values{exports.bounds.float64_values};
            auto const index{static_cast<std::uint32_t>(values.size())};
            values.push_back(exprs.float_as_double(id));
            return ok<Result>(Initializer{InitializerKind::float64, index});
        }

        if (id.kind() != ExprKind::IntegerLiteral) {
            return err<Result>(diagnostics_.add<DiagnosticKind::ExpectedANumericBound>(
                forms_.token_span(tokens_, operand)));
        }

        auto const integer{exprs.integer(id)};
        if (integer.negative && !packed_integer_fits(integer, 64, true)) {
            return err<Result>(
                diagnostics_.add<DiagnosticKind::S7IntegerBoundIsBelowTheSigned64BitRange>(
                    forms_.token_span(tokens_, operand)));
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
        auto key{unique_property(diagnostics_, tokens_, forms_, child, seen)};
        RETURN_IF_ERROR(key);
        auto const value{forms_.children(child)[1]};
        bool flag{};
        switch (*key) {
            case P::Minimum:
                ASSIGN_OR_RETURN(minimum, bound(value));
                break;
            case P::Maximum:
                ASSIGN_OR_RETURN(maximum, bound(value));
                break;
            case P::Positive:
                ASSIGN_OR_RETURN(flag, boolean(value, "positive"));
                flags.set_positive(flag);
                break;
            case P::Nonnegative:
                ASSIGN_OR_RETURN(flag, boolean(value, "nonnegative"));
                flags.set_nonnegative(flag);
                break;
            case P::Finite:
                ASSIGN_OR_RETURN(flag, boolean(value, "finite"));
                flags.set_finite(flag);
                break;
            case P::AllowNone:
                ASSIGN_OR_RETURN(flag, boolean(value, "allow-none"));
                flags.set_allow_none(flag);
                break;
            default:
                return unexpected_child(diagnostics_, tokens_, forms_, child);
        }
    }

    auto const has_minimum{minimum.kind != InitializerKind::absent};
    auto const has_maximum{maximum.kind != InitializerKind::absent};
    if (!has_minimum && !has_maximum && flags == S7FieldFlags{}) {
        return {};
    }
    if (has_minimum && has_maximum && bound_exceeds(exports.bounds, minimum, maximum)) {
        return diagnostics_.add<DiagnosticKind::S7FieldMinimumExceedsMaximum>(
            forms_.token_span(tokens_, form));
    }

    if (std::ranges::contains(std::span{exports.field_member}.subspan(start), *member)) {
        return diagnostics_.add<DiagnosticKind::DuplicateS7FieldName>(
            forms_.token_span(tokens_, form), *name);
    }

    exports.field_member.push_back(*member);
    exports.field_flags.push_back(flags);
    exports.field_minimum.push_back(minimum);
    exports.field_maximum.push_back(maximum);
    return {};
}

auto Interpreter::bind_s7_type(FormId form) -> DiagnosticId {
    using Result = DiagnosticId;
    auto const list{form.kind() == FormKind::List};
    auto const children{list ? forms_.children(form) : std::span<FormId const>{}};
    if (list && children.empty()) {
        return diagnostics_.add<DiagnosticKind::NestedDeclarationMustBeginWithASymbol>(
            forms_.token_span(tokens_, form));
    }

    auto type{named_type(list ? children.front() : form, TypeUse::export_target)};
    RETURN_IF_ERROR(type);
    auto const array{type->kind() == TypeKind::EnumArray};
    if (!array &&
        (type->kind() != TypeKind::Record || graph.records_.packed[type->record().value()])) {
        return diagnostics_.add<DiagnosticKind::InvalidExport>(
            forms_.token_span(tokens_, form), "S7", graph.name(*type));
    }
    if (exports.find(*type)) {
        return diagnostics_.add<DiagnosticKind::DuplicateExport>(
            forms_.token_span(tokens_, form), "S7", graph.name(*type));
    }
    if (array) {
        RETURN_IF_ERROR(
            validate_enum_array_keys(graph.enum_arrays_.index_type[type->enum_array().value()]));
    }

    auto const start{exports.field_member.size()};
    auto const row{static_cast<std::uint32_t>(exports.types.size())};
    exports.types.push_back(*type);
    detail::append_defaults(exports.flags, exports.reader_includes);
    if (list) {
        KeywordMask seen;
        for (auto child : children.subspan(1)) {
            if (array) {
                return unexpected_child(diagnostics_, tokens_, forms_, child);
            }
            if (forms_.head_keyword(tokens_, child) == P::Field) {
                RETURN_IF_ERROR(bind_s7_field(child, start));
                continue;
            }

            auto key{unique_property(diagnostics_, tokens_, forms_, child, seen)};
            RETURN_IF_ERROR(key);
            auto const operand{forms_.children(child)[1]};
            switch (*key) {
                case P::Form: {
                    auto id_result{eval(operand)};
                    RETURN_IF_ERROR(id_result);

                    auto const value{exprs.get_value(*id_result)};
                    if (value.kind() != ExprKind::Syntax) {
                        return diagnostics_.add<DiagnosticKind::UnknownKeyword>(
                            forms_.token_span(tokens_, operand),
                            "S7 form",
                            tokens_.text_id(forms_.token(operand)));
                    }

                    auto style{keyword(exprs.quoted(value), "S7 form", is_s7_form)};
                    RETURN_IF_ERROR(style);
                    exports.flags[row].set_positional(*style == P::Positional);
                    break;
                }
                case P::ReaderIncludes: {
                    auto includes{string_list(operand, *key)};
                    RETURN_IF_ERROR(includes);
                    exports.reader_includes.set(row, *includes);
                    break;
                }
                default:
                    return unexpected_child(diagnostics_, tokens_, forms_, child);
            }
        }
    }

    exports.field_ranges.push_back(declaration_range(start, exports.field_member.size()));
    return {};
}

auto Interpreter::analyze_s7(FormId form) -> DiagnosticId {
    using Result = DiagnosticId;

    for (auto request : forms_.children(form).subspan(1)) {
        auto const head{forms_.head_keyword(tokens_, request)};
        if (head != P::Constructors && head != P::Readers) {
            return unexpected_child(diagnostics_, tokens_, forms_, request);
        }

        auto const constructors{head == P::Constructors};
        auto args{operands(request, *head, constructors ? 2u : 1u)};
        RETURN_IF_ERROR(args);
        auto entries{*args};
        if (constructors) {
            auto path{forms_.text_id(diagnostics_, tokens_, entries.front(), "constructors path")};
            RETURN_IF_ERROR(path);
            if (!path->value) {
                return diagnostics_.add<DiagnosticKind::MustNotBeEmpty>(
                    forms_.token_span(tokens_, entries.front()), "constructors path");
            }

            exports.constructor_paths.push_back(*path);
            entries = entries.subspan(1);
        }

        auto const start{exports.types.size()};
        for (auto entry : entries) {
            RETURN_IF_ERROR(bind_s7_type(entry));
        }

        if (constructors) {
            exports.constructor_ranges.push_back(declaration_range(start, exports.types.size()));
        }
    }
    return {};
}

}
