#include <lispb/syntax/evaluator.h>

#include <ioj/expected.h>

#include <lispb/diagnostics.h>
#include <lispb/strings.h>
#include <lispb/syntax/forms.h>
#include <lispb/syntax/lexer.h>
#include <lispb/syntax/reader.h>
#include <lispb/syntax/sources.h>
#include <lispb/syntax/tokens.h>
#include <lispb/token_kind.h>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <concepts>
#include <format>
#include <limits>
#include <utility>

namespace lispb {
auto Evaluator::lookup(SourceFileId file, StringId name) const -> std::optional<BindingId> {
    if (file.value < scopes_.size()) {
        auto const& scope{scopes_[file.value]};
        if (auto found{scope.find(name)}; found != scope.end()) {
            return found->second;
        }
    }
    return {};
}
auto Evaluator::import(Diagnostics& diagnostics,
                       Sources const& sources,
                       Tokens const& tokens,
                       Forms const& forms,
                       SourceFileId file,
                       BindingId id,
                       FormId at) -> DiagnosticId {
    if (scopes_.size() <= file.value) {
        scopes_.resize(file.value + 1);
    }
    auto name{binding(id).name};
    auto [existing, inserted]{scopes_[file.value].emplace(name, id)};
    if (!inserted && existing->second != id) {
        return diagnostics.add<DiagnosticKind::duplicate_binding>(forms.span(tokens, at),
                                                                  sources.strings().view(name));
    }
    return {};
}
auto Evaluator::bind(Diagnostics& diagnostics,
                     Sources const& sources,
                     Tokens const& tokens,
                     Forms const& forms,
                     SourceFileId file,
                     StringId name,
                     BindingKind kind,
                     FormId form) -> ErrorOr<BindingId> {
    using Result = ErrorOr<BindingId>;

    BindingId id{static_cast<std::uint32_t>(definitions_.size())};
    definitions_.push_back({kind, name, form});
    if (auto error{import(diagnostics, sources, tokens, forms, file, id, form)}; error.value) {
        return ioj::err<Result>(FailureId::make(error));
    }

    return ioj::ok<Result>(id);
}
auto Evaluator::bind_macro(Diagnostics& diagnostics,
                           Sources const& sources,
                           Tokens const& tokens,
                           Forms const& forms,
                           SourceFileId file,
                           StringId name,
                           FormId form,
                           MacroDefinition definition) -> DiagnosticId {
    auto id_result{bind(diagnostics, sources, tokens, forms, file, name, BindingKind::macro, form)};
    if (!id_result) {
        return id_result.error();
    }
    auto const id{*id_result};
    macros_.emplace(id, std::move(definition));
    return {};
}
auto Evaluator::resolve(Diagnostics& diagnostics,
                        Sources& sources,
                        Tokens& tokens,
                        Forms& forms,
                        BindingId id) -> ErrorOr<ValueId> {
    using Result = ErrorOr<ValueId>;

    auto& definition{definitions_[id.value]};
    if (definition.state == DefinitionState::resolving) {
        return ioj::err<Result>(diagnostics.add<DiagnosticKind::cyclic_definition>(
            forms.span(tokens, definition.form), sources.strings().view(definition.name)));
    }
    if (definition.state == DefinitionState::pending) {
        definition.state = DefinitionState::resolving;
        auto evaluate_result{evaluate(diagnostics, sources, tokens, forms, definition.form)};
        if (!evaluate_result) {
            definition.state = DefinitionState::pending;
            return ioj::err<Result>(evaluate_result.error());
        }
        definition.value = *evaluate_result;
        definition.state = DefinitionState::resolved;
    }
    return ioj::ok<Result>(definition.value);
}

auto Evaluator::append(ValueKind kind, FormId origin, std::size_t index) -> ValueId {
    auto& origins{origins_[static_cast<std::size_t>(kind)]};
    assert(origins.size() == index);
    origins.push_back(origin);
    return ValueId{static_cast<std::uint32_t>(index), kind};
}
auto Evaluator::integer(ValueId id) const -> SignedMagnitude {
    assert(id.kind() == ValueKind::integer);
    return integers_[id.index()];
}
auto Evaluator::float32(ValueId id) const -> float {
    assert(id.kind() == ValueKind::float32);
    return float32_values_[id.index()];
}
auto Evaluator::float64(ValueId id) const -> double {
    assert(id.kind() == ValueKind::float64);
    return float64_values_[id.index()];
}
auto Evaluator::float_as_double(ValueId id) const -> double {
    return id.kind() == ValueKind::float32 ? static_cast<double>(float32(id)) : float64(id);
}
auto Evaluator::boolean(ValueId id) const -> bool {
    assert(id.kind() == ValueKind::boolean);
    return booleans_[id.index()] != 0;
}
auto Evaluator::string(ValueId id) const -> StringId {
    assert(id.kind() == ValueKind::string);
    return strings_[id.index()];
}
auto Evaluator::quoted(ValueId id) const -> FormId {
    assert(id.kind() == ValueKind::syntax);
    return quoted_forms_[id.index()];
}
auto Evaluator::integer(Diagnostics& diagnostics,
                        Sources& sources,
                        Tokens& tokens,
                        Forms& forms,
                        FormId form,
                        std::string_view purpose) -> ErrorOr<SignedMagnitude> {
    using Result = ErrorOr<SignedMagnitude>;

    auto id_result{evaluate(diagnostics, sources, tokens, forms, form)};
    if (!id_result) {
        return ioj::err<Result>(id_result.error());
    }
    auto id = *id_result;
    if (id.kind() == ValueKind::float32) {
        return ioj::err<Result>(diagnostics.add<DiagnosticKind::expected_integer_got_float32>(
            forms.span(tokens, form), purpose, float32(id)));
    }
    if (id.kind() == ValueKind::float64) {
        return ioj::err<Result>(diagnostics.add<DiagnosticKind::expected_integer_got_float64>(
            forms.span(tokens, form), purpose, float64(id)));
    }
    if (id.kind() != ValueKind::integer) {
        return ioj::err<Result>(diagnostics.add<DiagnosticKind::must_be_an_integer_got>(
            forms.span(tokens, form), purpose, spelling(id)));
    }
    return ioj::ok<Result>(integer(id));
}
auto Evaluator::spelling(ValueId id) const -> std::string {
    switch (id.kind()) {
        case ValueKind::boolean:
            return boolean(id) ? "true" : "false";
        case ValueKind::string:
            return "string";
        case ValueKind::syntax:
            return "quoted syntax";
        case ValueKind::integer:
            return to_string(integer(id));
        case ValueKind::float32:
            return format_float_literal(float32(id));
        case ValueKind::float64:
            return format_float_literal(float64(id));
    }
    std::unreachable();
}
auto Evaluator::syntax_value(FormId form) -> ValueId {
    quoted_forms_.push_back(form);
    return append(ValueKind::syntax, form, quoted_forms_.size() - 1);
}
auto Evaluator::evaluate(Diagnostics& diagnostics,
                         Sources& sources,
                         Tokens& tokens,
                         Forms& forms,
                         FormId form,
                         EvaluationScope const& scope) -> ErrorOr<ValueId> {
    using Result = ErrorOr<ValueId>;

    auto store_integer = [&](SignedMagnitude n) {
        integers_.push_back(n);
        return append(ValueKind::integer, form, integers_.size() - 1);
    };
    auto store_float32 = [&](float n) {
        float32_values_.push_back(n);
        return append(ValueKind::float32, form, float32_values_.size() - 1);
    };
    auto store_float64 = [&](double n) {
        float64_values_.push_back(n);
        return append(ValueKind::float64, form, float64_values_.size() - 1);
    };
    if (!forms.is_list(tokens, form)) {
        auto const token{forms.token(form)};
        switch (tokens.kind(token)) {
            case TokenKind::string:
                strings_.push_back(tokens.text_id(token));
                return ioj::ok<Result>(append(ValueKind::string, form, strings_.size() - 1));
            case TokenKind::boolean:
                booleans_.push_back(static_cast<std::uint8_t>(tokens.payload(token)));
                return ioj::ok<Result>(append(ValueKind::boolean, form, booleans_.size() - 1));
            case TokenKind::integer:
                return ioj::ok<Result>(store_integer(tokens.literal_integer(token)));
            case TokenKind::float32:
                return ioj::ok<Result>(store_float32(tokens.literal_float32(token)));
            case TokenKind::float64:
                return ioj::ok<Result>(store_float64(tokens.literal_float64(token)));
            case TokenKind::symbol: {
                auto const name{tokens.identifier(token)};
                for (auto frame{&scope}; frame; frame = frame->parent) {
                    auto const found{std::ranges::find(frame->bindings, name, &Binding::name)};
                    if (found != frame->bindings.end()) {
                        return ioj::ok<Result>(found->value);
                    }
                }

                if (auto id{lookup(forms.token_span(tokens, form).file, name)};
                    id && binding(*id).kind == BindingKind::value) {
                    return resolve(diagnostics, sources, tokens, forms, *id);
                }
                return ioj::err<Result>(diagnostics.add<DiagnosticKind::unbound_symbol>(
                    forms.span(tokens, form), tokens.text(sources.strings(), token)));
            }
            default:
                return ioj::err<Result>(diagnostics.add<DiagnosticKind::expected_a_numeric_literal>(
                    forms.span(tokens, form)));
        }
    }
    auto const head{forms.head(sources.strings(), tokens, form)};
    auto const count{forms.children(form).size()};
    auto operation = forms.head_keyword(tokens, form);
    if (!operation || !is_evaluation_form(*operation)) {
        if (!head.empty()) {
            auto symbol{forms.child(form, 0)};
            auto id{lookup(forms.token_span(tokens, symbol).file,
                           tokens.identifier(forms.token(symbol)))};
            if (id && binding(*id).kind == BindingKind::macro) {
                if (macro_depth_ >= 128) {
                    return ioj::err<Result>(
                        diagnostics.add<
                            DiagnosticKind::recursive_macro_expansion_or_expansion_limit_exceeded>(
                            forms.span(tokens, form)));
                }
                ++macro_depth_;
                struct DepthGuard {
                    decltype(macro_depth_)& depth;
                    ~DepthGuard() { --depth; }
                } guard{macro_depth_};
                auto expand_expression_result{
                    expand_expression(diagnostics, sources, tokens, forms, *this, form)};
                if (!expand_expression_result) {
                    return ioj::err<Result>(expand_expression_result.error());
                }
                return evaluate(
                    diagnostics, sources, tokens, forms, *expand_expression_result, scope);
            }
        }
        return ioj::err<Result>(
            diagnostics.add<DiagnosticKind::unknown_evaluation_form>(forms.span(tokens, form)));
    }
    switch (*operation) {
        case LanguageKeyword::splice:
            return ioj::err<Result>(
                diagnostics.add<DiagnosticKind::splice_requires_a_sibling_expansion_context>(
                    forms.span(tokens, form)));
        case LanguageKeyword::for_list:
            return collect(diagnostics, sources, tokens, forms, form, scope);
        case LanguageKeyword::gensym: {
            if (count != 1) {
                return ioj::err<Result>(
                    diagnostics.add<DiagnosticKind::gensym_expects_no_arguments>(
                        forms.span(tokens, form)));
            }
            return ioj::ok<Result>(
                syntax_value(fresh_symbol(sources, tokens, forms, forms.span(tokens, form))));
        }
        case LanguageKeyword::let_binding: {
            if (count != 3 || !forms.is_list(tokens, forms.child(form, 1))) {
                return ioj::err<Result>(
                    diagnostics.add<DiagnosticKind::expected_let_name_value_body>(
                        forms.span(tokens, form)));
            }
            auto const declarations{forms.child(form, 1)};
            auto const size{forms.children(declarations).size()};
            std::vector<Binding> bindings;
            bindings.reserve(size);
            for (std::size_t index{}; index < size; ++index) {
                auto const binding{forms.child(declarations, index)};
                if (forms.children(binding).size() != 2 ||
                    !forms.is_bare(tokens, forms.child(binding, 0))) {
                    return ioj::err<Result>(
                        diagnostics.add<DiagnosticKind::expected_name_value_in_let>(
                            forms.span(tokens, binding)));
                }
                auto const name{tokens.identifier(forms.token(forms.child(binding, 0)))};
                if (std::ranges::contains(bindings, name, &Binding::name)) {
                    return ioj::err<Result>(diagnostics.add<DiagnosticKind::duplicate_let_binding>(
                        forms.span(tokens, binding)));
                }
                auto evaluate_result{
                    evaluate(diagnostics, sources, tokens, forms, forms.child(binding, 1), scope)};
                if (!evaluate_result) {
                    return ioj::err<Result>(evaluate_result.error());
                }
                bindings.push_back({name, *evaluate_result});
            }
            return evaluate(
                diagnostics, sources, tokens, forms, forms.child(form, 2), {bindings, &scope});
        }
        case LanguageKeyword::quote:
        case LanguageKeyword::quasiquote: {
            if (count != 2) {
                return ioj::err<Result>(
                    diagnostics.add<DiagnosticKind::quotation_requires_one_operand>(
                        forms.span(tokens, form)));
            }
            auto operand = forms.child(form, 1);
            auto result{operand};
            if (operation != LanguageKeyword::quote) {
                auto expand_result{expand(diagnostics, sources, tokens, forms, operand, 1, scope)};
                if (!expand_result) {
                    return ioj::err<Result>(expand_result.error());
                }
                result = *expand_result;
            }
            quoted_forms_.push_back(result);
            return ioj::ok<Result>(append(ValueKind::syntax, form, quoted_forms_.size() - 1));
        }
        case LanguageKeyword::unquote:
            return ioj::err<Result>(diagnostics.add<DiagnosticKind::unquote_outside_quasiquote>(
                forms.span(tokens, form)));
        case LanguageKeyword::unquote_splicing:
            return ioj::err<Result>(
                diagnostics.add<DiagnosticKind::unquote_splicing_requires_a_quasiquoted_list>(
                    forms.span(tokens, form)));
        case LanguageKeyword::add:
        case LanguageKeyword::subtract:
        case LanguageKeyword::multiply:
        case LanguageKeyword::divide:
            break;
        default:
            return ioj::err<Result>(
                diagnostics.add<DiagnosticKind::unknown_evaluation_form>(forms.span(tokens, form)));
    }
    auto const op{*operation};
    auto incompatible = [&](ValueId rhs) -> FailureId {
        auto const span{forms.span(tokens, origin(rhs))};
        switch (rhs.kind()) {
            case ValueKind::integer:
                return diagnostics.add<DiagnosticKind::incompatible_integer_operand>(
                    span, integer(rhs), op);
            case ValueKind::float32:
                return diagnostics.add<DiagnosticKind::incompatible_float32_operand>(
                    span, float32(rhs), op);
            case ValueKind::float64:
                return diagnostics.add<DiagnosticKind::incompatible_float64_operand>(
                    span, float64(rhs), op);
            default:
                return diagnostics.add<DiagnosticKind::incompatible_operand>(
                    span, spelling(rhs), op);
        }
    };
    if ((op == LanguageKeyword::subtract && count < 2) ||
        (op == LanguageKeyword::divide && count < 3)) {
        return ioj::err<Result>(diagnostics.add<DiagnosticKind::expects_at_least_operands_got>(
            forms.span(tokens, form), op, op == LanguageKeyword::divide ? 2 : 1, count - 1));
    }
    if (count == 1) {
        return ioj::ok<Result>(
            store_integer(SignedMagnitude{op == LanguageKeyword::multiply ? 1 : 0}));
    }
    auto evaluate_result2{
        evaluate(diagnostics, sources, tokens, forms, forms.child(form, 1), scope)};
    if (!evaluate_result2) {
        return ioj::err<Result>(evaluate_result2.error());
    }
    auto first = *evaluate_result2;
    auto type = first.kind();
    if (is_float(first)) {
        auto fold = [&](auto result) -> ErrorOr<decltype(result)> {
            using LambdaResult = ErrorOr<decltype(result)>;

            using Float = decltype(result);
            if (op == LanguageKeyword::subtract && count == 2) {
                result = -result;
            }
            for (std::size_t i{2}; i < count; ++i) {
                auto evaluate_result{
                    evaluate(diagnostics, sources, tokens, forms, forms.child(form, i), scope)};
                if (!evaluate_result) {
                    return ioj::err<LambdaResult>(evaluate_result.error());
                }
                auto const rhs{*evaluate_result};
                if (rhs.kind() != type) {
                    return ioj::err<LambdaResult>(incompatible(rhs));
                }
                auto const value{static_cast<Float>(float_as_double(rhs))};
                switch (op) {
                    case LanguageKeyword::add:
                        result += value;
                        break;
                    case LanguageKeyword::subtract:
                        result -= value;
                        break;
                    case LanguageKeyword::multiply:
                        result *= value;
                        break;
                    case LanguageKeyword::divide:
                        if (value == 0) {
                            if constexpr (std::same_as<Float, float>) {
                                return ioj::err<LambdaResult>(
                                    diagnostics.add<DiagnosticKind::float32_division_by_zero>(
                                        forms.span(tokens, form), result, value));
                            } else {
                                return ioj::err<LambdaResult>(
                                    diagnostics.add<DiagnosticKind::float64_division_by_zero>(
                                        forms.span(tokens, form), result, value));
                            }
                        }
                        result /= value;
                        break;
                    default:
                        std::unreachable();
                }
                if (!std::isfinite(result)) {
                    return ioj::err<LambdaResult>(
                        diagnostics.add<DiagnosticKind::floating_result_out_of_range>(
                            forms.span(tokens, form)));
                }
            }
            return ioj::ok<LambdaResult>(result);
        };
        if (type == ValueKind::float32) {
            auto fold_result{fold(float32(first))};
            if (!fold_result) {
                return ioj::err<Result>(fold_result.error());
            }
            return ioj::ok<Result>(store_float32(*fold_result));
        }
        auto fold_result2{fold(float64(first))};
        if (!fold_result2) {
            return ioj::err<Result>(fold_result2.error());
        }
        return ioj::ok<Result>(store_float64(*fold_result2));
    }
    if (type != ValueKind::integer) {
        return ioj::err<Result>(diagnostics.add<DiagnosticKind::expected_number_got>(
            forms.span(tokens, origin(first)), spelling(first)));
    }
    auto n{integer(first)};
    if (op == LanguageKeyword::subtract && count == 2) {
        n = SignedMagnitude::from_parts(!n.negative, n.magnitude);
    }
    for (std::size_t i{2}; i < count; ++i) {
        auto evaluate_result3{
            evaluate(diagnostics, sources, tokens, forms, forms.child(form, i), scope)};
        if (!evaluate_result3) {
            return ioj::err<Result>(evaluate_result3.error());
        }
        auto const rhs{*evaluate_result3};
        if (rhs.kind() != type) {
            return ioj::err<Result>(incompatible(rhs));
        }
        auto v = integer(rhs);
        auto a = n.magnitude;
        auto b = v.magnitude;
        constexpr auto max = std::numeric_limits<std::uint64_t>::max();
        if (op == LanguageKeyword::multiply || op == LanguageKeyword::divide) {
            if (op == LanguageKeyword::divide && b == 0) {
                return ioj::err<Result>(diagnostics.add<DiagnosticKind::integer_division_by_zero>(
                    forms.span(tokens, form), n));
            }
            if (op == LanguageKeyword::multiply && b && a > max / b) {
                return ioj::err<Result>(
                    diagnostics.add<DiagnosticKind::integer_multiplication_overflow>(
                        forms.span(tokens, form), a, b));
            }
            n = SignedMagnitude::from_parts(n.negative != v.negative,
                                            op == LanguageKeyword::multiply ? a * b : a / b);
        } else {
            auto sign = v.negative != (op == LanguageKeyword::subtract);
            if (n.negative == sign) {
                if (a > max - b) {
                    return ioj::err<Result>(
                        diagnostics.add<DiagnosticKind::integer_addition_or_subtraction_overflow>(
                            forms.span(tokens, form), op, a, b));
                }
                n = SignedMagnitude::from_parts(sign, a + b);
            } else {
                n = SignedMagnitude::from_parts(a > b ? n.negative : sign, a > b ? a - b : b - a);
            }
        }
    }
    return ioj::ok<Result>(store_integer(n));
}
auto Evaluator::collect(Diagnostics& diagnostics,
                        Sources& sources,
                        Tokens& tokens,
                        Forms& forms,
                        FormId form,
                        EvaluationScope const& scope) -> ErrorOr<ValueId> {
    using Result = ErrorOr<ValueId>;

    if (forms.children(form).size() != 3) {
        return ioj::err<Result>(
            diagnostics.add<DiagnosticKind::expected_for_list_pattern_sequence_body>(
                forms.span(tokens, form)));
    }
    auto const clause{forms.child(form, 1)};
    if (forms.children(clause).size() != 2) {
        return ioj::err<Result>(
            diagnostics.add<DiagnosticKind::expected_pattern_sequence_in_for_list>(
                forms.span(tokens, clause)));
    }
    auto const pattern{forms.child(clause, 0)};
    auto const destructure{forms.is_list(tokens, pattern)};
    std::vector<Binding> bindings;
    auto bind_name = [&](FormId field) -> DiagnosticId {
        auto const name{tokens.identifier(forms.token(field))};
        if (!forms.is_bare(tokens, field) ||
            std::ranges::contains(bindings, name, &Binding::name)) {
            return diagnostics.add<DiagnosticKind::expected_a_distinct_binding_name_in_for_list>(
                forms.span(tokens, field));
        }
        bindings.push_back({name, {}});
        return {};
    };
    if (destructure) {
        for (auto field : forms.children(pattern)) {
            if (auto error{bind_name(field)}; error.value) {
                return ioj::err<Result>(FailureId::make(error));
            }
        }
    } else {
        if (auto error{bind_name(pattern)}; error.value) {
            return ioj::err<Result>(FailureId::make(error));
        }
    }

    auto const sequence{forms.child(clause, 1)};
    auto value_result{evaluate(diagnostics, sources, tokens, forms, sequence, scope)};
    if (!value_result) {
        return ioj::err<Result>(value_result.error());
    }
    auto const value{*value_result};
    if (value.kind() != ValueKind::syntax || !forms.is_list(tokens, quoted(value))) {
        return ioj::err<Result>(diagnostics.add<DiagnosticKind::for_list_requires_list_syntax>(
            forms.span(tokens, sequence)));
    }

    auto const rows{quoted(value)};
    auto const count{forms.children(rows).size()};
    auto const body{forms.child(form, 2)};
    std::vector<FormId> results;
    results.reserve(count);
    for (std::size_t i{}; i < count; ++i) {
        auto const row{forms.child(rows, i)};
        if (destructure &&
            (!forms.is_list(tokens, row) || forms.children(row).size() != bindings.size())) {
            return ioj::err<Result>(
                diagnostics.add<DiagnosticKind::for_list_expects_a_row_with_fields>(
                    forms.span(tokens, row), bindings.size()));
        }
        for (std::size_t j{}; j < bindings.size(); ++j) {
            bindings[j].value = syntax_value(destructure ? forms.child(row, j) : row);
        }
        auto evaluate_result{
            evaluate(diagnostics, sources, tokens, forms, body, {bindings, &scope})};
        if (!evaluate_result) {
            return ioj::err<Result>(evaluate_result.error());
        }
        results.push_back(materialize(sources, tokens, forms, body, *evaluate_result));
    }
    return ioj::ok<Result>(syntax_value(
        forms.add_list(tokens, forms.token(form), results, forms.closing_span(tokens, form))));
}
auto Evaluator::fresh_symbol(Sources& sources, Tokens& tokens, Forms& forms, SourceSpan const span)
    -> FormId {
    auto const spelling{std::format("lispb_gensym_{}", next_symbol_++)};
    auto properties{classify_word(spelling)};
    properties.spelling.set_macro_name(false);
    auto& store{sources.strings()};
    auto const text{store.intern(spelling)};
    return forms.add_leaf(
        tokens, tokens.add(store, TokenKind::symbol, text, span, {}, 0, properties.spelling));
}

auto Evaluator::materialize(
    Sources& sources, Tokens& tokens, Forms& forms, FormId form, ValueId value) -> FormId {
    auto& strings{sources.strings()};
    auto const span{forms.span(tokens, form)};
    auto literal = [&](TokenKind kind, std::uint32_t payload) {
        return forms.add_leaf(tokens, tokens.add(strings, kind, {}, span, {}, payload));
    };
    switch (value.kind()) {
        case ValueKind::syntax:
            return quoted(value);
        case ValueKind::string:
            return forms.add_leaf(tokens,
                                  tokens.add(strings, TokenKind::string, string(value), span));
        case ValueKind::integer:
            return literal(TokenKind::integer, tokens.store_literal(integer(value)));
        case ValueKind::float32:
            return literal(TokenKind::float32, tokens.store_literal(float32(value)));
        case ValueKind::float64:
            return literal(TokenKind::float64, tokens.store_literal(float64(value)));
        case ValueKind::boolean:
            return literal(TokenKind::boolean, boolean(value));
    }
    std::unreachable();
}
auto Evaluator::expand(Diagnostics& diagnostics,
                       Sources& sources,
                       Tokens& tokens,
                       Forms& forms,
                       FormId form,
                       unsigned depth,
                       EvaluationScope const& scope) -> ErrorOr<FormId> {
    using Result = ErrorOr<FormId>;

    if (!forms.is_list(tokens, form)) {
        return ioj::ok<Result>(form);
    }
    auto const head{forms.head_keyword(tokens, form)};
    auto const count{forms.children(form).size()};
    if (head == LanguageKeyword::unquote || head == LanguageKeyword::unquote_splicing ||
        head == LanguageKeyword::quasiquote) {
        if (count != 2) {
            return ioj::err<Result>(diagnostics.add<DiagnosticKind::quotation_requires_one_operand>(
                forms.span(tokens, form)));
        }
        if (head == LanguageKeyword::unquote_splicing && depth == 1) {
            return ioj::err<Result>(
                diagnostics.add<DiagnosticKind::unquote_splicing_requires_a_quasiquoted_list>(
                    forms.span(tokens, form)));
        }
        if (head == LanguageKeyword::unquote && depth == 1) {
            auto operand = forms.child(form, 1);
            auto id_result{evaluate(diagnostics, sources, tokens, forms, operand, scope)};
            if (!id_result) {
                return ioj::err<Result>(id_result.error());
            }
            auto id = *id_result;
            return ioj::ok<Result>(materialize(sources, tokens, forms, operand, id));
        }
        depth = head == LanguageKeyword::quasiquote ? depth + 1 : depth - 1;
    }
    std::vector<FormId> children;
    bool changed{};

    for (std::size_t i{}; i < count; ++i) {
        auto child = forms.child(form, i);
        if (depth == 1 && forms.head_keyword(tokens, child) == LanguageKeyword::unquote_splicing) {
            if (forms.children(child).size() != 2) {
                return ioj::err<Result>(
                    diagnostics.add<DiagnosticKind::unquote_splicing_requires_one_operand>(
                        forms.span(tokens, child)));
            }
            auto evaluate_result{
                evaluate(diagnostics, sources, tokens, forms, forms.child(child, 1), scope)};
            if (!evaluate_result) {
                return ioj::err<Result>(evaluate_result.error());
            }
            auto const value{*evaluate_result};
            if (value.kind() != ValueKind::syntax || !forms.is_list(tokens, quoted(value))) {
                return ioj::err<Result>(
                    diagnostics.add<DiagnosticKind::unquote_splicing_requires_list_syntax>(
                        forms.span(tokens, child)));
            }
            if (!changed) {
                children.append_range(forms.children(form).first(i));
                changed = true;
            }
            children.append_range(forms.children(quoted(value)));
            continue;
        }
        auto expanded_result{expand(diagnostics, sources, tokens, forms, child, depth, scope)};
        if (!expanded_result) {
            return ioj::err<Result>(expanded_result.error());
        }
        auto expanded = *expanded_result;
        if (child != expanded && !changed) {
            children.reserve(count);
            children.append_range(forms.children(form).first(i));
            changed = true;
        }
        if (changed) {
            children.push_back(expanded);
        }
    }
    return ioj::ok<Result>(
        changed
            ? forms.add_list(tokens, forms.token(form), children, forms.closing_span(tokens, form))
            : form);
}
auto Evaluator::boolean(Diagnostics& diagnostics,
                        Sources& sources,
                        Tokens& tokens,
                        Forms& forms,
                        FormId const form,
                        std::string_view const purpose) -> ErrorOr<bool> {
    using Result = ErrorOr<bool>;

    auto id_result{evaluate(diagnostics, sources, tokens, forms, form)};
    if (!id_result) {
        return ioj::err<Result>(id_result.error());
    }
    auto const id{*id_result};
    if (id.kind() != ValueKind::boolean) {
        return ioj::err<Result>(diagnostics.add<DiagnosticKind::must_be_true_or_false>(
            forms.span(tokens, form), purpose));
    }
    return ioj::ok<Result>(boolean(id));
}

auto Evaluator::bounded_integer(Diagnostics& diagnostics,
                                Sources& sources,
                                Tokens& tokens,
                                Forms& forms,
                                FormId const form,
                                std::string_view const purpose) -> ErrorOr<int> {
    using Result = ErrorOr<int>;

    auto n_result{integer(diagnostics, sources, tokens, forms, form, purpose)};
    if (!n_result) {
        return ioj::err<Result>(n_result.error());
    }
    auto const n{*n_result};
    auto const max{static_cast<std::uint64_t>(std::numeric_limits<int>::max())};
    if (n.magnitude > max + static_cast<unsigned>(n.negative)) {
        return ioj::err<Result>(
            diagnostics.add<DiagnosticKind::is_out_of_range>(forms.span(tokens, form), purpose));
    }
    return ioj::ok<Result>(static_cast<int>(n.negative ? -static_cast<std::int64_t>(n.magnitude)
                                                       : static_cast<std::int64_t>(n.magnitude)));
}

auto Evaluator::number(Diagnostics& diagnostics,
                       Sources& sources,
                       Tokens& tokens,
                       Forms& forms,
                       FormId const form,
                       std::string_view const purpose) -> ErrorOr<double> {
    using Result = ErrorOr<double>;

    auto id_result{evaluate(diagnostics, sources, tokens, forms, form)};
    if (!id_result) {
        return ioj::err<Result>(id_result.error());
    }
    auto const id{*id_result};
    if (id.kind() == ValueKind::integer) {
        return ioj::err<Result>(diagnostics.add<DiagnosticKind::expected_float_got_integer>(
            forms.span(tokens, form), purpose, integer(id)));
    }
    if (!is_float(id)) {
        return ioj::err<Result>(diagnostics.add<DiagnosticKind::requires_a_float_got>(
            forms.span(tokens, form), purpose, spelling(id)));
    }
    return ioj::ok<Result>(float_as_double(id));
}

}
