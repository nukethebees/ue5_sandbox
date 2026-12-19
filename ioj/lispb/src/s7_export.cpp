#include "s7_export.h"

#include "schema_analysis.h"
#include "schema_columns.h"

#include <lispb/declaration_schema.h>
#include <lispb/diagnostics.h>
#include <lispb/error_or.h>
#include <lispb/evaluator.h>
#include <lispb/fields.h>
#include <lispb/forms.h>
#include <lispb/language_keyword.h>
#include <lispb/packed_integer_value.h>
#include <lispb/sources.h>
#include <lispb/strings.h>
#include <lispb/tokens.h>
#include <lispb/type_graph.h>

#include <algorithm>
#include <cmath>
#include <compare>
#include <format>
#include <iterator>
#include <set>
#include <span>
#include <string_view>

namespace lispb {
using P = LanguageKeyword;

auto scheme_field_name(Strings const& strings, StringId name) -> std::string {
    std::string key{strings.view(name)};
    std::ranges::replace(key, '_', '-');
    return key;
}

auto S7Exports::tag(Strings const& strings, TypeGraph const& graph, std::uint32_t row) const
    -> std::string {
    if (tags[row].value) {
        return std::string{strings.view(tags[row])};
    }

    auto name{snake_case_type_name(strings.view(graph.name(types[row])), false)};
    std::ranges::replace(name, '_', '-');
    return name;
}

auto S7Exports::find(TypeId type) const -> std::optional<std::uint32_t> {
    auto const it{std::ranges::find(types, type)};
    if (it == types.end()) {
        return std::nullopt;
    }
    return static_cast<std::uint32_t>(it - types.begin());
}

auto SchemaAnalyzer::validate_enum_array_keys(TypeId enumeration) -> DiagnosticId {
    auto const& enums{graph.enums};
    auto const values{enums.values(enumeration)};
    for (auto value : values) {
        auto const name{enums.spelling(value)};
        auto const key{diagnostics.strings().view(name)};
        if (key.empty() ||
            key.find_first_not_of(
                "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_.?!") !=
                std::string_view::npos) {
            return diagnostics.add<DiagnosticKind::invalid_s7_field_name>({}, key);
        }

        auto const previous{std::views::iota(values.front(), value)};
        if (std::ranges::contains(
                previous, name, [&](std::uint32_t prior) { return enums.spelling(prior); })) {
            return diagnostics.add<DiagnosticKind::duplicate_s7_field_name>({}, key);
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

static auto bound_exceeds(InitializerValues const& bounds,
                          SchemaInitializer minimum,
                          SchemaInitializer maximum) -> bool {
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

auto SchemaAnalyzer::bind_s7_field(FormId form, S7Exports& exports, std::size_t start)
    -> DiagnosticId {
    using Result = DiagnosticId;
    auto fields{read_fields(form, P::field, 1, is_s7_field_properties)};
    RETURN_IF_ERROR(fields);
    auto name{symbol(fields->positional(0), "S7 field")};
    RETURN_IF_ERROR(name);

    auto const& records{graph.records};
    auto const members{records.members(exports.types.back())};
    auto const member{std::ranges::find(
        members, *name, [&](std::uint32_t id) { return records.member_name[id]; })};
    if (member == members.end()) {
        return diagnostics.add<DiagnosticKind::invalid_s7_field_name>(
            forms.token_span(tokens, form), str(*name));
    }

    auto positive{boolean_or(*fields, P::positive)};
    RETURN_IF_ERROR(positive);
    auto nonnegative{boolean_or(*fields, P::nonnegative)};
    RETURN_IF_ERROR(nonnegative);
    auto finite{boolean_or(*fields, P::finite)};
    RETURN_IF_ERROR(finite);
    auto allow_none{boolean_or(*fields, P::allow_none)};
    RETURN_IF_ERROR(allow_none);
    S7FieldFlags const flags{*positive, *nonnegative, *finite, *allow_none};

    auto bound = [&](LanguageKeyword key) -> ErrorOr<SchemaInitializer> {
        using Result = ErrorOr<SchemaInitializer>;

        auto const operand{fields->optional(key)};
        if (!operand) {
            return ok<Result>(SchemaInitializer{});
        }

        auto id_result{evaluator.evaluate(*operand)};
        RETURN_IF_ERROR(id_result);
        auto const id{*id_result};
        if (evaluator.is_float(id)) {
            auto& values{exports.bounds.float64_values};
            auto const index{static_cast<std::uint32_t>(values.size())};
            values.push_back(evaluator.float_as_double(id));
            return ok<Result>(SchemaInitializer{InitializerKind::float64, index});
        }

        if (id.kind() != ValueKind::integer) {
            return err<Result>(diagnostics.add<DiagnosticKind::expected_a_numeric_bound>(
                forms.token_span(tokens, *operand)));
        }

        auto const integer{evaluator.integer(id)};
        if (integer.negative && !packed_integer_fits(integer, 64, true)) {
            return err<Result>(
                diagnostics.add<DiagnosticKind::s7_integer_bound_is_below_the_signed_64_bit_range>(
                    forms.token_span(tokens, *operand)));
        }

        auto& values{exports.bounds.integers};
        auto const index{static_cast<std::uint32_t>(values.size())};
        values.push_back(integer);
        return ok<Result>(SchemaInitializer{InitializerKind::integer, index});
    };

    auto minimum{bound(P::minimum)};
    RETURN_IF_ERROR(minimum);
    auto maximum{bound(P::maximum)};
    RETURN_IF_ERROR(maximum);
    auto const has_minimum{minimum->kind != InitializerKind::absent};
    auto const has_maximum{maximum->kind != InitializerKind::absent};
    if (!has_minimum && !has_maximum && flags == S7FieldFlags{}) {
        return {};
    }
    if (has_minimum && has_maximum && bound_exceeds(exports.bounds, *minimum, *maximum)) {
        return diagnostics.add<DiagnosticKind::s7_field_minimum_exceeds_maximum>(
            forms.token_span(tokens, form));
    }

    if (std::ranges::contains(std::span{exports.field_member}.subspan(start), *member)) {
        return diagnostics.add<DiagnosticKind::duplicate_s7_field_name>(
            forms.token_span(tokens, form), str(*name));
    }

    exports.field_member.push_back(*member);
    exports.field_flags.push_back(flags);
    exports.field_minimum.push_back(*minimum);
    exports.field_maximum.push_back(*maximum);
    return {};
}

auto SchemaAnalyzer::bind_s7_type(FormId form, S7Exports& exports) -> DiagnosticId {
    using Result = DiagnosticId;
    auto const list{forms.is_list(tokens, form)};
    if (list && forms.children(form).empty()) {
        return diagnostics.add<DiagnosticKind::nested_declaration_must_begin_with_a_symbol>(
            forms.token_span(tokens, form));
    }

    auto type{export_binding(list ? forms.children(form).front() : form)};
    RETURN_IF_ERROR(type);
    auto const array{type->kind() == P::enum_array};
    if (!array && (type->kind() != P::record || graph.records.packed[type->index()])) {
        return diagnostics.add<DiagnosticKind::invalid_export>(
            forms.token_span(tokens, form), "S7", str(graph.name(*type)));
    }
    if (exports.find(*type)) {
        return diagnostics.add<DiagnosticKind::duplicate_export>(
            forms.token_span(tokens, form), "S7", str(graph.name(*type)));
    }
    if (array) {
        RETURN_IF_ERROR(validate_enum_array_keys(graph.enum_arrays.index_type.type(type->index())));
    }

    auto const start{exports.field_member.size()};
    auto const row{static_cast<std::uint32_t>(exports.types.size())};
    exports.types.push_back(*type);
    detail::append_defaults(exports.tags, exports.flags, exports.reader_includes);
    if (list) {
        auto fields{read_fields(form,
                                type->kind(),
                                0,
                                array ? is_s7_array_properties : is_s7_record_properties,
                                array ? nullptr : is_s7_declarations)};
        RETURN_IF_ERROR(fields);
        if (auto tag{fields->optional(P::tag)}) {
            ASSIGN_OR_RETURN(exports.tags[row], text_id(*tag, "S7 record tag"));
            if (!exports.tags[row].value) {
                return diagnostics.add<DiagnosticKind::invalid_s7_constructor_tag>(
                    forms.token_span(tokens, *tag), "");
            }
        }
        if (auto invocation{fields->optional(P::form)}) {
            auto value{evaluator.evaluate(*invocation)};
            RETURN_IF_ERROR(value);
            if (value->kind() != ValueKind::syntax) {
                return diagnostics.add<DiagnosticKind::unknown_keyword>(
                    forms.token_span(tokens, *invocation),
                    "S7 form",
                    tokens.text(sources.strings(), forms.token(*invocation)));
            }
            auto style{keyword(evaluator.quoted(*value), "S7 form", is_s7_form)};
            RETURN_IF_ERROR(style);
            exports.flags[row].set_positional(*style == P::positional);
        }

        auto constructor{boolean_or(*fields, P::constructor, true)};
        RETURN_IF_ERROR(constructor);
        exports.flags[row].set_registration_only(!*constructor);
        auto includes{optional_list(*fields, P::reader_includes)};
        RETURN_IF_ERROR(includes);
        exports.reader_includes.set(row, *includes);
        for (auto const& field : fields->declarations()) {
            RETURN_IF_ERROR(bind_s7_field(field.form, exports, start));
        }
    }

    exports.field_ranges.push_back(declaration_range(start, exports.field_member.size()));
    return {};
}

auto SchemaAnalyzer::analyze_s7(FormId form, S7Exports& exports) -> DiagnosticId {
    using Result = DiagnosticId;
    auto fields{read_fields(form, P::export_s7, 0, is_s7_export_properties)};
    RETURN_IF_ERROR(fields);
    if (auto path{fields->optional(P::constructors)}) {
        if (exports.constructors_path.value) {
            return diagnostics.add<DiagnosticKind::duplicate_property>(
                forms.token_span(tokens, *path), "constructors");
        }
        ASSIGN_OR_RETURN(exports.constructors_path, text_id(*path, "constructors path"));
        if (!exports.constructors_path.value) {
            return diagnostics.add<DiagnosticKind::must_not_be_empty>(
                forms.token_span(tokens, *path), "constructors path");
        }
    }

    for (auto entry : fields->references()) {
        RETURN_IF_ERROR(bind_s7_type(entry, exports));
    }
    return {};
}

auto scheme_constructors(Diagnostics& diagnostics, TypeGraph const& graph, S7Exports const& exports)
    -> ErrorOr<std::string> {
    using Result = ErrorOr<std::string>;

    auto const text{[&](StringId id) { return std::string{diagnostics.strings().view(id)}; }};
    std::set<std::string> tags;
    std::string names;
    std::string source;
    auto const& records{graph.records};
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

    auto const count{exports.types.size()};
    for (std::uint32_t row{}; row < count; ++row) {
        auto const type{exports.types[row]};
        auto const constructor{!exports.flags[row].registration_only()};
        auto const tag{exports.tag(diagnostics.strings(), graph, row)};
        if (tag.empty() ||
            tag.find_first_not_of(
                "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_?!") !=
                std::string::npos ||
            (tag.front() >= '0' && tag.front() <= '9')) {
            return err<Result>(
                diagnostics.add<DiagnosticKind::invalid_s7_constructor_tag>({}, tag));
        }

        if (!tags.insert(tag).second) {
            return err<Result>(diagnostics.add<DiagnosticKind::duplicate_s7_record_tag>({}, tag));
        }

        if (constructor && std::ranges::contains(reserved, tag)) {
            return err<Result>(
                diagnostics.add<DiagnosticKind::duplicate_s7_record_function>({}, tag));
        }

        std::string fields;
        auto const append_key = [&](std::string const& key) {
            std::format_to(std::back_inserter(fields), "{}:{}", fields.empty() ? "" : " ", key);
        };

        if (type.kind() == LanguageKeyword::enum_array) {
            for (auto value : graph.enums.values(graph.enum_arrays.index_type.type(type.index()))) {
                append_key(text(graph.enums.spelling(value)));
            }
        } else if (constructor) {
            auto const parameters{records.constructor_members[type.index()]};
            if (!std::ranges::equal(parameters, records.members(type))) {
                return err<Result>(diagnostics.add<DiagnosticKind::unsupported_s7_constructor>(
                    {}, text(graph.name(type))));
            }
            for (auto member : parameters) {
                append_key(scheme_field_name(diagnostics.strings(), records.member_name[member]));
            }
        } else {
            for (auto member : records.members(type)) {
                append_key(scheme_field_name(diagnostics.strings(), records.member_name[member]));
            }
        }

        if (constructor) {
            names += " " + tag;
            source += std::format("(define {} (ioj-constructor :{} #({}) {}))\n",
                                  tag,
                                  tag,
                                  fields,
                                  exports.flags[row].positional() ? "#t" : "#f");
        } else {
            source += std::format("(ioj-register-record :{} #({}))\n", tag, fields);
        }
    }

    return ok<Result>(";; Generated by LispB. Do not edit.\n"
                      "(import \"Libraries/records.scm\" ioj-register-record ioj-constructor)\n\n"
                      "(export" +
                      names + ")\n\n" + source);
}

}
