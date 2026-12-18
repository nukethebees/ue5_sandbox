#include <lispb/evaluator.h>

#include <ioj/index_span.h>

#include <lispb/diagnostics.h>
#include <lispb/error_or.h>
#include <lispb/forms.h>
#include <lispb/lexer.h>
#include <lispb/sources.h>
#include <lispb/strings.h>
#include <lispb/token_kind.h>
#include <lispb/tokens.h>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <concepts>
#include <format>
#include <limits>
#include <span>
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

auto Evaluator::import(SourceFileId file, BindingId id, FormId at) -> DiagnosticId {
    if (scopes_.size() <= file.value) {
        scopes_.resize(file.value + 1);
    }

    auto name{binding(id).name};
    auto [existing, inserted]{scopes_[file.value].emplace(name, id)};
    if (!inserted && existing->second != id) {
        return diagnostics_.add<DiagnosticKind::duplicate_binding>(forms_.span(tokens_, at),
                                                                   sources_.strings().view(name));
    }

    return {};
}

auto Evaluator::bind(SourceFileId file,
                     StringId name,
                     BindingKind kind,
                     FormId form,
                     LanguageKeyword declaration_keyword) -> ErrorOr<BindingId> {
    using Result = ErrorOr<BindingId>;

    BindingId id{static_cast<std::uint32_t>(definitions_.size())};
    definitions_.push_back({kind, name, form, declaration_keyword, file});
    RETURN_IF_ERROR(import(file, id, form));

    return ok<Result>(id);
}

auto Evaluator::validate_exports(std::span<ioj::IndexSpan const> roots) const -> DiagnosticId {
    using Result = DiagnosticId;

    for (auto range : roots) {
        for (auto form : forms_.items(range)) {
            if (forms_.head_keyword(tokens_, form) != LanguageKeyword::export_names) {
                continue;
            }

            auto const file{forms_.token_span(tokens_, form).file};
            for (auto item : forms_.children(form).subspan(1)) {
                auto name{forms_.identifier(diagnostics_, sources_, tokens_, item, "export name")};
                RETURN_IF_ERROR(name);
                auto const id{lookup(file, *name)};
                if (!id || binding(*id).source != file) {
                    return diagnostics_.add<DiagnosticKind::cannot_export_an_unbound_name>(
                        forms_.token_span(tokens_, item));
                }
            }
        }
    }

    return {};
}

auto Evaluator::evaluate_definitions() -> DiagnosticId {
    using Result = DiagnosticId;

    auto const count{definitions_.size()};
    for (std::uint32_t i{}; i < count; ++i) {
        if (definitions_[i].kind == BindingKind::value) {
            RETURN_IF_ERROR(resolve(BindingId{i}));
        }
    }

    return {};
}

auto Evaluator::resolve(BindingId id) -> ErrorOr<ValueId> {
    using Result = ErrorOr<ValueId>;

    auto& definition{definitions_[id.value]};
    if (definition.state == DefinitionState::resolving) {
        return err<Result>(diagnostics_.add<DiagnosticKind::cyclic_definition>(
            forms_.span(tokens_, definition.form), sources_.strings().view(definition.name)));
    }

    if (definition.state == DefinitionState::pending) {
        definition.state = DefinitionState::resolving;

        auto evaluate_result{evaluate(definition.form)};
        if (!evaluate_result) {
            definition.state = DefinitionState::pending;

            return err<Result>(evaluate_result.error());
        }

        definition.value = *evaluate_result;
        definition.state = DefinitionState::resolved;
    }

    return ok<Result>(definition.value);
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

auto Evaluator::integer(FormId form, std::string_view purpose) -> ErrorOr<SignedMagnitude> {
    using Result = ErrorOr<SignedMagnitude>;

    auto id_result{evaluate(form)};
    RETURN_IF_ERROR(id_result);
    auto id = *id_result;
    if (id.kind() == ValueKind::float32) {
        return err<Result>(diagnostics_.add<DiagnosticKind::expected_integer_got_float32>(
            forms_.span(tokens_, form), purpose, float32(id)));
    }

    if (id.kind() == ValueKind::float64) {
        return err<Result>(diagnostics_.add<DiagnosticKind::expected_integer_got_float64>(
            forms_.span(tokens_, form), purpose, float64(id)));
    }

    if (id.kind() != ValueKind::integer) {
        return err<Result>(diagnostics_.add<DiagnosticKind::must_be_an_integer_got>(
            forms_.span(tokens_, form), purpose, spelling(id)));
    }

    return ok<Result>(integer(id));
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

auto Evaluator::evaluate(FormId form, EvaluationScope const& scope) -> ErrorOr<ValueId> {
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

    if (!forms_.is_list(tokens_, form)) {
        auto const token{forms_.token(form)};

        switch (tokens_.kind(token)) {
            case TokenKind::string:
                strings_.push_back(tokens_.text_id(token));
                return ok<Result>(append(ValueKind::string, form, strings_.size() - 1));
            case TokenKind::boolean:
                booleans_.push_back(static_cast<std::uint8_t>(tokens_.payload(token)));
                return ok<Result>(append(ValueKind::boolean, form, booleans_.size() - 1));
            case TokenKind::integer:
                return ok<Result>(store_integer(tokens_.literal_integer(token)));
            case TokenKind::float32:
                return ok<Result>(store_float32(tokens_.literal_float32(token)));
            case TokenKind::float64:
                return ok<Result>(store_float64(tokens_.literal_float64(token)));
            case TokenKind::symbol: {
                auto const name{tokens_.identifier(token)};

                for (auto frame{&scope}; frame; frame = frame->parent) {
                    auto const found{std::ranges::find(frame->bindings, name, &Binding::name)};
                    if (found != frame->bindings.end()) {
                        return ok<Result>(found->value);
                    }
                }

                if (auto id{lookup(forms_.token_span(tokens_, form).file, name)};
                    id && binding(*id).kind == BindingKind::value) {
                    return resolve(*id);
                }

                return err<Result>(diagnostics_.add<DiagnosticKind::unbound_symbol>(
                    forms_.span(tokens_, form), tokens_.text(sources_.strings(), token)));
            }
            default:
                return err<Result>(diagnostics_.add<DiagnosticKind::expected_a_numeric_literal>(
                    forms_.span(tokens_, form)));
        }
    }

    auto const head{forms_.head(sources_.strings(), tokens_, form)};
    auto const count{forms_.children(form).size()};
    auto operation = forms_.head_keyword(tokens_, form);
    if (!operation || !is_evaluation_form(*operation)) {
        if (!head.empty()) {
            auto symbol{forms_.child(form, 0)};
            auto id{lookup(forms_.token_span(tokens_, symbol).file,
                           tokens_.identifier(forms_.token(symbol)))};
            if (id && binding(*id).kind == BindingKind::macro) {
                if (macro_depth_ >= 128) {
                    return err<Result>(
                        diagnostics_.add<
                            DiagnosticKind::recursive_macro_expansion_or_expansion_limit_exceeded>(
                            forms_.span(tokens_, form)));
                }

                ++macro_depth_;
                struct DepthGuard {
                    decltype(macro_depth_)& depth;
                    ~DepthGuard() { --depth; }
                } guard{macro_depth_};

                auto expand_expression_result{expand_expression(form)};
                RETURN_IF_ERROR(expand_expression_result);

                return evaluate(*expand_expression_result, scope);
            }
        }

        return err<Result>(
            diagnostics_.add<DiagnosticKind::unknown_evaluation_form>(forms_.span(tokens_, form)));
    }

    switch (*operation) {
        case LanguageKeyword::splice:
            return err<Result>(
                diagnostics_.add<DiagnosticKind::splice_requires_a_sibling_expansion_context>(
                    forms_.span(tokens_, form)));
        case LanguageKeyword::for_list:
            return collect(form, scope);
        case LanguageKeyword::gensym: {
            if (count != 1) {
                return err<Result>(diagnostics_.add<DiagnosticKind::gensym_expects_no_arguments>(
                    forms_.span(tokens_, form)));
            }

            return ok<Result>(syntax_value(fresh_symbol(forms_.span(tokens_, form))));
        }
        case LanguageKeyword::let_binding: {
            if (count != 3 || !forms_.is_list(tokens_, forms_.child(form, 1))) {
                return err<Result>(diagnostics_.add<DiagnosticKind::expected_let_name_value_body>(
                    forms_.span(tokens_, form)));
            }

            auto const declarations{forms_.child(form, 1)};
            auto const size{forms_.children(declarations).size()};
            std::vector<Binding> bindings;
            bindings.reserve(size);

            for (std::size_t index{}; index < size; ++index) {
                auto const binding{forms_.child(declarations, index)};
                if (forms_.children(binding).size() != 2 ||
                    !forms_.is_bare(tokens_, forms_.child(binding, 0))) {
                    return err<Result>(diagnostics_.add<DiagnosticKind::expected_name_value_in_let>(
                        forms_.span(tokens_, binding)));
                }

                auto const name{tokens_.identifier(forms_.token(forms_.child(binding, 0)))};
                if (std::ranges::contains(bindings, name, &Binding::name)) {
                    return err<Result>(diagnostics_.add<DiagnosticKind::duplicate_let_binding>(
                        forms_.span(tokens_, binding)));
                }

                auto evaluate_result{evaluate(forms_.child(binding, 1), scope)};
                RETURN_IF_ERROR(evaluate_result);
                bindings.push_back({name, *evaluate_result});
            }

            return evaluate(forms_.child(form, 2), {bindings, &scope});
        }
        case LanguageKeyword::quote:
        case LanguageKeyword::quasiquote: {
            if (count != 2) {
                return err<Result>(diagnostics_.add<DiagnosticKind::quotation_requires_one_operand>(
                    forms_.span(tokens_, form)));
            }

            auto operand = forms_.child(form, 1);
            auto result{operand};

            if (operation != LanguageKeyword::quote) {
                ASSIGN_OR_RETURN(result, expand(operand, 1, scope));
            }

            quoted_forms_.push_back(result);
            return ok<Result>(append(ValueKind::syntax, form, quoted_forms_.size() - 1));
        }
        case LanguageKeyword::unquote:
            return err<Result>(diagnostics_.add<DiagnosticKind::unquote_outside_quasiquote>(
                forms_.span(tokens_, form)));
        case LanguageKeyword::unquote_splicing:
            return err<Result>(
                diagnostics_.add<DiagnosticKind::unquote_splicing_requires_a_quasiquoted_list>(
                    forms_.span(tokens_, form)));
        case LanguageKeyword::add:
        case LanguageKeyword::subtract:
        case LanguageKeyword::multiply:
        case LanguageKeyword::divide:
            break;
        default:
            return err<Result>(diagnostics_.add<DiagnosticKind::unknown_evaluation_form>(
                forms_.span(tokens_, form)));
    }

    auto const op{*operation};
    auto incompatible = [&](ValueId rhs) -> FailureId {
        auto const span{forms_.span(tokens_, origin(rhs))};

        switch (rhs.kind()) {
            case ValueKind::integer:
                return diagnostics_.add<DiagnosticKind::incompatible_integer_operand>(
                    span, integer(rhs), op);
            case ValueKind::float32:
                return diagnostics_.add<DiagnosticKind::incompatible_float32_operand>(
                    span, float32(rhs), op);
            case ValueKind::float64:
                return diagnostics_.add<DiagnosticKind::incompatible_float64_operand>(
                    span, float64(rhs), op);
            default:
                return diagnostics_.add<DiagnosticKind::incompatible_operand>(
                    span, spelling(rhs), op);
        }
    };

    if ((op == LanguageKeyword::subtract && count < 2) ||
        (op == LanguageKeyword::divide && count < 3)) {
        return err<Result>(diagnostics_.add<DiagnosticKind::expects_at_least_operands_got>(
            forms_.span(tokens_, form), op, op == LanguageKeyword::divide ? 2 : 1, count - 1));
    }

    if (count == 1) {
        return ok<Result>(store_integer(SignedMagnitude{op == LanguageKeyword::multiply ? 1 : 0}));
    }

    auto evaluate_result2{evaluate(forms_.child(form, 1), scope)};
    RETURN_IF_ERROR(evaluate_result2);
    auto first = *evaluate_result2;
    auto type = first.kind();

    if (is_float(first)) {
        auto fold = [&](auto result) -> ErrorOr<decltype(result)> {
            using Result = ErrorOr<decltype(result)>;

            using Float = decltype(result);
            if (op == LanguageKeyword::subtract && count == 2) {
                result = -result;
            }

            for (std::size_t i{2}; i < count; ++i) {
                auto evaluate_result{evaluate(forms_.child(form, i), scope)};
                RETURN_IF_ERROR(evaluate_result);
                auto const rhs{*evaluate_result};
                if (rhs.kind() != type) {
                    return err<Result>(incompatible(rhs));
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
                                return err<Result>(
                                    diagnostics_.add<DiagnosticKind::float32_division_by_zero>(
                                        forms_.span(tokens_, form), result, value));
                            } else {
                                return err<Result>(
                                    diagnostics_.add<DiagnosticKind::float64_division_by_zero>(
                                        forms_.span(tokens_, form), result, value));
                            }
                        }

                        result /= value;
                        break;
                    default:
                        std::unreachable();
                }

                if (!std::isfinite(result)) {
                    return err<Result>(
                        diagnostics_.add<DiagnosticKind::floating_result_out_of_range>(
                            forms_.span(tokens_, form)));
                }
            }

            return ok<Result>(result);
        };

        if (type == ValueKind::float32) {
            auto fold_result{fold(float32(first))};
            RETURN_IF_ERROR(fold_result);

            return ok<Result>(store_float32(*fold_result));
        }

        auto fold_result2{fold(float64(first))};
        RETURN_IF_ERROR(fold_result2);

        return ok<Result>(store_float64(*fold_result2));
    }

    if (type != ValueKind::integer) {
        return err<Result>(diagnostics_.add<DiagnosticKind::expected_number_got>(
            forms_.span(tokens_, origin(first)), spelling(first)));
    }

    auto n{integer(first)};
    if (op == LanguageKeyword::subtract && count == 2) {
        n = SignedMagnitude::from_parts(!n.negative, n.magnitude);
    }

    for (std::size_t i{2}; i < count; ++i) {
        auto evaluate_result3{evaluate(forms_.child(form, i), scope)};
        RETURN_IF_ERROR(evaluate_result3);
        auto const rhs{*evaluate_result3};
        if (rhs.kind() != type) {
            return err<Result>(incompatible(rhs));
        }

        auto v = integer(rhs);
        auto a = n.magnitude;
        auto b = v.magnitude;
        constexpr auto max = std::numeric_limits<std::uint64_t>::max();

        if (op == LanguageKeyword::multiply || op == LanguageKeyword::divide) {
            if (op == LanguageKeyword::divide && b == 0) {
                return err<Result>(diagnostics_.add<DiagnosticKind::integer_division_by_zero>(
                    forms_.span(tokens_, form), n));
            }

            if (op == LanguageKeyword::multiply && b && a > max / b) {
                return err<Result>(
                    diagnostics_.add<DiagnosticKind::integer_multiplication_overflow>(
                        forms_.span(tokens_, form), a, b));
            }

            n = SignedMagnitude::from_parts(n.negative != v.negative,
                                            op == LanguageKeyword::multiply ? a * b : a / b);
        } else {
            auto sign = v.negative != (op == LanguageKeyword::subtract);
            if (n.negative == sign) {
                if (a > max - b) {
                    return err<Result>(
                        diagnostics_.add<DiagnosticKind::integer_addition_or_subtraction_overflow>(
                            forms_.span(tokens_, form), op, a, b));
                }

                n = SignedMagnitude::from_parts(sign, a + b);
            } else {
                n = SignedMagnitude::from_parts(a > b ? n.negative : sign, a > b ? a - b : b - a);
            }
        }
    }

    return ok<Result>(store_integer(n));
}

auto Evaluator::collect(FormId form, EvaluationScope const& scope) -> ErrorOr<ValueId> {
    using Result = ErrorOr<ValueId>;

    if (forms_.children(form).size() != 3) {
        return err<Result>(
            diagnostics_.add<DiagnosticKind::expected_for_list_pattern_sequence_body>(
                forms_.span(tokens_, form)));
    }

    auto const clause{forms_.child(form, 1)};
    if (forms_.children(clause).size() != 2) {
        return err<Result>(diagnostics_.add<DiagnosticKind::expected_pattern_sequence_in_for_list>(
            forms_.span(tokens_, clause)));
    }

    auto const pattern{forms_.child(clause, 0)};
    auto const destructure{forms_.is_list(tokens_, pattern)};
    std::vector<Binding> bindings;
    auto bind_name = [&](FormId field) -> DiagnosticId {
        auto const name{tokens_.identifier(forms_.token(field))};
        if (!forms_.is_bare(tokens_, field) ||
            std::ranges::contains(bindings, name, &Binding::name)) {
            return diagnostics_.add<DiagnosticKind::expected_a_distinct_binding_name_in_for_list>(
                forms_.span(tokens_, field));
        }

        bindings.push_back({name, {}});
        return {};
    };

    if (destructure) {
        for (auto field : forms_.children(pattern)) {
            RETURN_IF_ERROR(bind_name(field));
        }
    } else {
        RETURN_IF_ERROR(bind_name(pattern));
    }

    auto const sequence{forms_.child(clause, 1)};
    auto value_result{evaluate(sequence, scope)};
    RETURN_IF_ERROR(value_result);
    auto const value{*value_result};
    if (value.kind() != ValueKind::syntax || !forms_.is_list(tokens_, quoted(value))) {
        return err<Result>(diagnostics_.add<DiagnosticKind::for_list_requires_list_syntax>(
            forms_.span(tokens_, sequence)));
    }

    auto const rows{quoted(value)};
    auto const count{forms_.children(rows).size()};
    auto const body{forms_.child(form, 2)};
    std::vector<FormId> results;
    results.reserve(count);

    for (std::size_t i{}; i < count; ++i) {
        auto const row{forms_.child(rows, i)};
        if (destructure &&
            (!forms_.is_list(tokens_, row) || forms_.children(row).size() != bindings.size())) {
            return err<Result>(diagnostics_.add<DiagnosticKind::for_list_expects_a_row_with_fields>(
                forms_.span(tokens_, row), bindings.size()));
        }

        for (std::size_t j{}; j < bindings.size(); ++j) {
            bindings[j].value = syntax_value(destructure ? forms_.child(row, j) : row);
        }

        auto evaluate_result{evaluate(body, {bindings, &scope})};
        RETURN_IF_ERROR(evaluate_result);
        results.push_back(materialize(body, *evaluate_result));
    }

    return ok<Result>(syntax_value(
        forms_.add_list(tokens_, forms_.token(form), results, forms_.closing_span(tokens_, form))));
}

auto Evaluator::fresh_symbol(SourceSpan const span) -> FormId {
    auto const spelling{std::format("lispb_gensym_{}", next_symbol_++)};
    auto properties{classify_word(spelling)};
    properties.spelling.set_macro_name(false);

    auto& store{sources_.strings()};
    auto const text{store.intern(spelling)};

    return forms_.add_leaf(
        tokens_, tokens_.add(store, TokenKind::symbol, text, span, {}, 0, properties.spelling));
}

auto Evaluator::materialize(FormId form, ValueId value) -> FormId {
    auto& strings{sources_.strings()};
    auto const span{forms_.span(tokens_, form)};
    auto literal = [&](TokenKind kind, std::uint32_t payload) {
        return forms_.add_leaf(tokens_, tokens_.add(strings, kind, {}, span, {}, payload));
    };

    switch (value.kind()) {
        case ValueKind::syntax:
            return quoted(value);
        case ValueKind::string:
            return forms_.add_leaf(tokens_,
                                   tokens_.add(strings, TokenKind::string, string(value), span));
        case ValueKind::integer:
            return literal(TokenKind::integer, tokens_.store_literal(integer(value)));
        case ValueKind::float32:
            return literal(TokenKind::float32, tokens_.store_literal(float32(value)));
        case ValueKind::float64:
            return literal(TokenKind::float64, tokens_.store_literal(float64(value)));
        case ValueKind::boolean:
            return literal(TokenKind::boolean, boolean(value));
    }

    std::unreachable();
}

auto Evaluator::expand(FormId form, unsigned depth, EvaluationScope const& scope)
    -> ErrorOr<FormId> {
    using Result = ErrorOr<FormId>;

    if (!forms_.is_list(tokens_, form)) {
        return ok<Result>(form);
    }

    auto const head{forms_.head_keyword(tokens_, form)};
    auto const count{forms_.children(form).size()};

    if (head == LanguageKeyword::unquote || head == LanguageKeyword::unquote_splicing ||
        head == LanguageKeyword::quasiquote) {
        if (count != 2) {
            return err<Result>(diagnostics_.add<DiagnosticKind::quotation_requires_one_operand>(
                forms_.span(tokens_, form)));
        }

        if (head == LanguageKeyword::unquote_splicing && depth == 1) {
            return err<Result>(
                diagnostics_.add<DiagnosticKind::unquote_splicing_requires_a_quasiquoted_list>(
                    forms_.span(tokens_, form)));
        }

        if (head == LanguageKeyword::unquote && depth == 1) {
            auto operand = forms_.child(form, 1);
            auto id_result{evaluate(operand, scope)};
            RETURN_IF_ERROR(id_result);
            auto id = *id_result;

            return ok<Result>(materialize(operand, id));
        }

        depth = head == LanguageKeyword::quasiquote ? depth + 1 : depth - 1;
    }

    std::vector<FormId> children;
    bool changed{};

    for (std::size_t i{}; i < count; ++i) {
        auto child = forms_.child(form, i);

        if (depth == 1 &&
            forms_.head_keyword(tokens_, child) == LanguageKeyword::unquote_splicing) {
            if (forms_.children(child).size() != 2) {
                return err<Result>(
                    diagnostics_.add<DiagnosticKind::unquote_splicing_requires_one_operand>(
                        forms_.span(tokens_, child)));
            }

            auto evaluate_result{evaluate(forms_.child(child, 1), scope)};
            RETURN_IF_ERROR(evaluate_result);
            auto const value{*evaluate_result};
            if (value.kind() != ValueKind::syntax || !forms_.is_list(tokens_, quoted(value))) {
                return err<Result>(
                    diagnostics_.add<DiagnosticKind::unquote_splicing_requires_list_syntax>(
                        forms_.span(tokens_, child)));
            }

            if (!changed) {
                children.append_range(forms_.children(form).first(i));
                changed = true;
            }

            children.append_range(forms_.children(quoted(value)));
            continue;
        }

        auto expanded_result{expand(child, depth, scope)};
        RETURN_IF_ERROR(expanded_result);
        auto expanded = *expanded_result;
        if (child != expanded && !changed) {
            children.reserve(count);
            children.append_range(forms_.children(form).first(i));
            changed = true;
        }

        if (changed) {
            children.push_back(expanded);
        }
    }

    return ok<Result>(
        changed ? forms_.add_list(
                      tokens_, forms_.token(form), children, forms_.closing_span(tokens_, form))
                : form);
}

auto Evaluator::boolean(FormId const form, std::string_view const purpose) -> ErrorOr<bool> {
    using Result = ErrorOr<bool>;

    auto id_result{evaluate(form)};
    RETURN_IF_ERROR(id_result);
    auto const id{*id_result};
    if (id.kind() != ValueKind::boolean) {
        return err<Result>(diagnostics_.add<DiagnosticKind::must_be_true_or_false>(
            forms_.span(tokens_, form), purpose));
    }

    return ok<Result>(boolean(id));
}

auto Evaluator::bounded_integer(FormId const form, std::string_view const purpose) -> ErrorOr<int> {
    using Result = ErrorOr<int>;

    auto n_result{integer(form, purpose)};
    RETURN_IF_ERROR(n_result);
    auto const n{*n_result};
    auto const max{static_cast<std::uint64_t>(std::numeric_limits<int>::max())};
    if (n.magnitude > max + static_cast<unsigned>(n.negative)) {
        return err<Result>(
            diagnostics_.add<DiagnosticKind::is_out_of_range>(forms_.span(tokens_, form), purpose));
    }

    return ok<Result>(static_cast<int>(n.negative ? -static_cast<std::int64_t>(n.magnitude)
                                                  : static_cast<std::int64_t>(n.magnitude)));
}

auto Evaluator::number(FormId const form, std::string_view const purpose) -> ErrorOr<double> {
    using Result = ErrorOr<double>;

    auto id_result{evaluate(form)};
    RETURN_IF_ERROR(id_result);
    auto const id{*id_result};
    if (id.kind() == ValueKind::integer) {
        return err<Result>(diagnostics_.add<DiagnosticKind::expected_float_got_integer>(
            forms_.span(tokens_, form), purpose, integer(id)));
    }

    if (!is_float(id)) {
        return err<Result>(diagnostics_.add<DiagnosticKind::requires_a_float_got>(
            forms_.span(tokens_, form), purpose, spelling(id)));
    }

    return ok<Result>(float_as_double(id));
}

}
