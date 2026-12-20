#include <lispb/evaluator.h>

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
#include <utility>

namespace lispb {

auto Evaluator::local_binding(SourceFileId file, StringId name) -> FileBinding* {
    for (auto& binding : bindings_) {
        if (binding.source == file && binding.name == name) {
            return &binding;
        }
    }

    return nullptr;
}

auto Evaluator::lookup(SourceFileId file, StringId name) -> FileBinding* {
    if (auto local{local_binding(file, name)}) {
        return local;
    }

    for (auto const& item : imports_) {
        if (item.consumer == file && item.name == name) {
            return local_binding(item.provider, name);
        }
    }

    return nullptr;
}

auto Evaluator::check_imports(std::span<StringId const> module_names) -> DiagnosticId {
    auto const& strings{sources_.strings()};
    for (auto const& [consumer, provider, name, requested] : imports_) {
        auto const binding{local_binding(provider, name)};
        if (!binding) {
            return diagnostics_.add<DiagnosticKind::ModuleDoesNotDefine>(
                forms_.token_span(tokens_, requested),
                strings.view(module_names[provider.value]),
                strings.view(name));
        }

        if (lookup(consumer, name) != binding) {
            return diagnostics_.add<DiagnosticKind::DuplicateBinding>(
                forms_.span(tokens_, requested), strings.view(name));
        }
    }

    return {};
}

auto Evaluator::bind(FileBinding binding) -> DiagnosticId {
    if (local_binding(binding.source, binding.name)) {
        return diagnostics_.add<DiagnosticKind::DuplicateBinding>(
            forms_.span(tokens_, binding.form), sources_.strings().view(binding.name));
    }

    bindings_.push_back(binding);
    return {};
}

auto Evaluator::evaluate_definitions() -> DiagnosticId {
    using Result = DiagnosticId;

    for (auto& binding : bindings_) {
        if (binding.keyword == LanguageKeyword::Definition) {
            RETURN_IF_ERROR(resolve(binding));
        }
    }

    return {};
}

auto Evaluator::resolve(FileBinding& definition) -> ErrorOr<ValueId> {
    using Result = ErrorOr<ValueId>;

    if (definition.state == DefinitionState::resolving) {
        return err<Result>(diagnostics_.add<DiagnosticKind::CyclicDefinition>(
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
    assert(id.kind() == ValueKind::Integer);
    return integers_[id.index()];
}

auto Evaluator::float32(ValueId id) const -> float {
    assert(id.kind() == ValueKind::Float32);
    return float32_values_[id.index()];
}

auto Evaluator::float64(ValueId id) const -> double {
    assert(id.kind() == ValueKind::Float64);
    return float64_values_[id.index()];
}

auto Evaluator::float_as_double(ValueId id) const -> double {
    return id.kind() == ValueKind::Float32 ? static_cast<double>(float32(id)) : float64(id);
}

auto Evaluator::boolean(ValueId id) const -> bool {
    assert(id.kind() == ValueKind::Boolean);
    return booleans_[id.index()] != 0;
}

auto Evaluator::string(ValueId id) const -> StringId {
    assert(id.kind() == ValueKind::String);
    return strings_[id.index()];
}

auto Evaluator::quoted(ValueId id) const -> FormId {
    assert(id.kind() == ValueKind::Syntax);
    return quoted_forms_[id.index()];
}

auto Evaluator::integer(FormId form, std::string_view purpose) -> ErrorOr<SignedMagnitude> {
    using Result = ErrorOr<SignedMagnitude>;

    auto id_result{evaluate(form)};
    RETURN_IF_ERROR(id_result);
    auto id = *id_result;
    if (id.kind() == ValueKind::Float32) {
        return err<Result>(diagnostics_.add<DiagnosticKind::ExpectedIntegerGotFloat32>(
            forms_.span(tokens_, form), purpose, float32(id)));
    }

    if (id.kind() == ValueKind::Float64) {
        return err<Result>(diagnostics_.add<DiagnosticKind::ExpectedIntegerGotFloat64>(
            forms_.span(tokens_, form), purpose, float64(id)));
    }

    if (id.kind() != ValueKind::Integer) {
        return err<Result>(diagnostics_.add<DiagnosticKind::MustBeAnIntegerGot>(
            forms_.span(tokens_, form), purpose, spelling(id)));
    }

    return ok<Result>(integer(id));
}

auto Evaluator::spelling(ValueId id) const -> std::string {
    switch (id.kind()) {
        case ValueKind::Boolean:
            return boolean(id) ? "true" : "false";
        case ValueKind::String:
            return "string";
        case ValueKind::Syntax:
            return "quoted syntax";
        case ValueKind::Integer:
            return to_string(integer(id));
        case ValueKind::Float32:
            return format_float_literal(float32(id));
        case ValueKind::Float64:
            return format_float_literal(float64(id));
    }

    std::unreachable();
}

auto Evaluator::syntax_value(FormId form) -> ValueId {
    quoted_forms_.push_back(form);
    return append(ValueKind::Syntax, form, quoted_forms_.size() - 1);
}

auto Evaluator::evaluate(FormId form, EvaluationScope const& scope) -> ErrorOr<ValueId> {
    using Result = ErrorOr<ValueId>;

    auto store_integer = [&](SignedMagnitude n) {
        integers_.push_back(n);
        return append(ValueKind::Integer, form, integers_.size() - 1);
    };

    auto store_float32 = [&](float n) {
        float32_values_.push_back(n);
        return append(ValueKind::Float32, form, float32_values_.size() - 1);
    };

    auto store_float64 = [&](double n) {
        float64_values_.push_back(n);
        return append(ValueKind::Float64, form, float64_values_.size() - 1);
    };

    if (!forms_.is_list(tokens_, form)) {
        auto const token{forms_.token(form)};

        switch (tokens_.kind(token)) {
            case TokenKind::String:
                strings_.push_back(tokens_.text_id(token));
                return ok<Result>(append(ValueKind::String, form, strings_.size() - 1));
            case TokenKind::Boolean:
                booleans_.push_back(static_cast<std::uint8_t>(tokens_.payload(token)));
                return ok<Result>(append(ValueKind::Boolean, form, booleans_.size() - 1));
            case TokenKind::Integer:
                return ok<Result>(store_integer(tokens_.literal_integer(token)));
            case TokenKind::Float32:
                return ok<Result>(store_float32(tokens_.literal_float32(token)));
            case TokenKind::Float64:
                return ok<Result>(store_float64(tokens_.literal_float64(token)));
            case TokenKind::Symbol: {
                auto const name{tokens_.identifier(token)};

                for (auto frame{&scope}; frame; frame = frame->parent) {
                    auto const found{std::ranges::find(frame->bindings, name, &Binding::name)};
                    if (found != frame->bindings.end()) {
                        return ok<Result>(found->value);
                    }
                }

                if (auto binding{lookup(forms_.token_span(tokens_, form).file, name)};
                    binding && binding->keyword == LanguageKeyword::Definition) {
                    return resolve(*binding);
                }

                return err<Result>(diagnostics_.add<DiagnosticKind::UnboundSymbol>(
                    forms_.span(tokens_, form), tokens_.text(sources_.strings(), token)));
            }
            default:
                return err<Result>(diagnostics_.add<DiagnosticKind::ExpectedANumericLiteral>(
                    forms_.span(tokens_, form)));
        }
    }

    auto const head{forms_.head(sources_.strings(), tokens_, form)};
    auto const count{forms_.children(form).size()};
    auto operation = forms_.head_keyword(tokens_, form);
    if (!operation || !is_evaluation_form(*operation)) {
        if (!head.empty()) {
            auto symbol{forms_.child(form, 0)};
            auto const binding{lookup(forms_.token_span(tokens_, symbol).file,
                                      tokens_.identifier(forms_.token(symbol)))};
            if (binding && binding->keyword == LanguageKeyword::Macro) {
                if (macro_depth_ >= 128) {
                    return err<Result>(
                        diagnostics_
                            .add<DiagnosticKind::RecursiveMacroExpansionOrExpansionLimitExceeded>(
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
            diagnostics_.add<DiagnosticKind::UnknownEvaluationForm>(forms_.span(tokens_, form)));
    }

    switch (*operation) {
        case LanguageKeyword::Splice:
            return err<Result>(
                diagnostics_.add<DiagnosticKind::SpliceRequiresASiblingExpansionContext>(
                    forms_.span(tokens_, form)));
        case LanguageKeyword::ForList:
            return collect(form, scope);
        case LanguageKeyword::Gensym: {
            if (count != 1) {
                return err<Result>(diagnostics_.add<DiagnosticKind::GensymExpectsNoArguments>(
                    forms_.span(tokens_, form)));
            }

            return ok<Result>(syntax_value(fresh_symbol(forms_.span(tokens_, form))));
        }
        case LanguageKeyword::LetBinding: {
            if (count != 3 || !forms_.is_list(tokens_, forms_.child(form, 1))) {
                return err<Result>(diagnostics_.add<DiagnosticKind::ExpectedLetNameValueBody>(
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
                    return err<Result>(diagnostics_.add<DiagnosticKind::ExpectedNameValueInLet>(
                        forms_.span(tokens_, binding)));
                }

                StringId name;
                ASSIGN_OR_RETURN(
                    name,
                    forms_.identifier(
                        diagnostics_, sources_, tokens_, forms_.child(binding, 0), "let binding"));
                if (std::ranges::contains(bindings, name, &Binding::name)) {
                    return err<Result>(diagnostics_.add<DiagnosticKind::DuplicateLetBinding>(
                        forms_.span(tokens_, binding)));
                }

                auto evaluate_result{evaluate(forms_.child(binding, 1), scope)};
                RETURN_IF_ERROR(evaluate_result);
                bindings.push_back({name, *evaluate_result});
            }

            return evaluate(forms_.child(form, 2), {bindings, &scope});
        }
        case LanguageKeyword::Quote:
        case LanguageKeyword::Quasiquote: {
            if (count != 2) {
                return err<Result>(diagnostics_.add<DiagnosticKind::QuotationRequiresOneOperand>(
                    forms_.span(tokens_, form)));
            }

            auto operand = forms_.child(form, 1);
            auto result{operand};

            if (operation != LanguageKeyword::Quote) {
                ASSIGN_OR_RETURN(result, expand(operand, 1, scope));
            }

            quoted_forms_.push_back(result);
            return ok<Result>(append(ValueKind::Syntax, form, quoted_forms_.size() - 1));
        }
        case LanguageKeyword::Unquote:
            return err<Result>(diagnostics_.add<DiagnosticKind::UnquoteOutsideQuasiquote>(
                forms_.span(tokens_, form)));
        case LanguageKeyword::UnquoteSplicing:
            return err<Result>(
                diagnostics_.add<DiagnosticKind::UnquoteSplicingRequiresAQuasiquotedList>(
                    forms_.span(tokens_, form)));
        case LanguageKeyword::Add:
        case LanguageKeyword::Subtract:
        case LanguageKeyword::Multiply:
        case LanguageKeyword::Divide:
            break;
        default:
            return err<Result>(diagnostics_.add<DiagnosticKind::UnknownEvaluationForm>(
                forms_.span(tokens_, form)));
    }

    auto const op{*operation};
    auto incompatible = [&](ValueId rhs) -> FailureId {
        auto const span{forms_.span(tokens_, origin(rhs))};

        switch (rhs.kind()) {
            case ValueKind::Integer:
                return diagnostics_.add<DiagnosticKind::IncompatibleIntegerOperand>(
                    span, integer(rhs), op);
            case ValueKind::Float32:
                return diagnostics_.add<DiagnosticKind::IncompatibleFloat32Operand>(
                    span, float32(rhs), op);
            case ValueKind::Float64:
                return diagnostics_.add<DiagnosticKind::IncompatibleFloat64Operand>(
                    span, float64(rhs), op);
            default:
                return diagnostics_.add<DiagnosticKind::IncompatibleOperand>(
                    span, spelling(rhs), op);
        }
    };

    if ((op == LanguageKeyword::Subtract && count < 2) ||
        (op == LanguageKeyword::Divide && count < 3)) {
        return err<Result>(diagnostics_.add<DiagnosticKind::ExpectsAtLeastOperandsGot>(
            forms_.span(tokens_, form), op, op == LanguageKeyword::Divide ? 2 : 1, count - 1));
    }

    if (count == 1) {
        return ok<Result>(store_integer(SignedMagnitude{op == LanguageKeyword::Multiply ? 1 : 0}));
    }

    auto evaluate_result2{evaluate(forms_.child(form, 1), scope)};
    RETURN_IF_ERROR(evaluate_result2);
    auto first = *evaluate_result2;
    auto type = first.kind();

    if (is_float(first)) {
        auto fold = [&](auto result) -> ErrorOr<decltype(result)> {
            using Result = ErrorOr<decltype(result)>;

            using Float = decltype(result);
            if (op == LanguageKeyword::Subtract && count == 2) {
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
                    case LanguageKeyword::Add:
                        result += value;
                        break;
                    case LanguageKeyword::Subtract:
                        result -= value;
                        break;
                    case LanguageKeyword::Multiply:
                        result *= value;
                        break;
                    case LanguageKeyword::Divide:
                        if (value == 0) {
                            if constexpr (std::same_as<Float, float>) {
                                return err<Result>(
                                    diagnostics_.add<DiagnosticKind::Float32DivisionByZero>(
                                        forms_.span(tokens_, form), result, value));
                            } else {
                                return err<Result>(
                                    diagnostics_.add<DiagnosticKind::Float64DivisionByZero>(
                                        forms_.span(tokens_, form), result, value));
                            }
                        }

                        result /= value;
                        break;
                    default:
                        std::unreachable();
                }

                if (!std::isfinite(result)) {
                    return err<Result>(diagnostics_.add<DiagnosticKind::FloatingResultOutOfRange>(
                        forms_.span(tokens_, form)));
                }
            }

            return ok<Result>(result);
        };

        if (type == ValueKind::Float32) {
            auto fold_result{fold(float32(first))};
            RETURN_IF_ERROR(fold_result);

            return ok<Result>(store_float32(*fold_result));
        }

        auto fold_result2{fold(float64(first))};
        RETURN_IF_ERROR(fold_result2);

        return ok<Result>(store_float64(*fold_result2));
    }

    if (type != ValueKind::Integer) {
        return err<Result>(diagnostics_.add<DiagnosticKind::ExpectedNumberGot>(
            forms_.span(tokens_, origin(first)), spelling(first)));
    }

    auto n{integer(first)};
    if (op == LanguageKeyword::Subtract && count == 2) {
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

        if (op == LanguageKeyword::Multiply || op == LanguageKeyword::Divide) {
            if (op == LanguageKeyword::Divide && b == 0) {
                return err<Result>(diagnostics_.add<DiagnosticKind::IntegerDivisionByZero>(
                    forms_.span(tokens_, form), n));
            }

            if (op == LanguageKeyword::Multiply && b && a > max / b) {
                return err<Result>(diagnostics_.add<DiagnosticKind::IntegerMultiplicationOverflow>(
                    forms_.span(tokens_, form), a, b));
            }

            n = SignedMagnitude::from_parts(n.negative != v.negative,
                                            op == LanguageKeyword::Multiply ? a * b : a / b);
        } else {
            auto sign = v.negative != (op == LanguageKeyword::Subtract);
            if (n.negative == sign) {
                if (a > max - b) {
                    return err<Result>(
                        diagnostics_.add<DiagnosticKind::IntegerAdditionOrSubtractionOverflow>(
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
        return err<Result>(diagnostics_.add<DiagnosticKind::ExpectedForListPatternSequenceBody>(
            forms_.span(tokens_, form)));
    }

    auto const clause{forms_.child(form, 1)};
    if (forms_.children(clause).size() != 2) {
        return err<Result>(diagnostics_.add<DiagnosticKind::ExpectedPatternSequenceInForList>(
            forms_.span(tokens_, clause)));
    }

    auto const pattern{forms_.child(clause, 0)};
    auto const destructure{forms_.is_list(tokens_, pattern)};
    std::vector<Binding> bindings;
    auto bind_name = [&](FormId field) -> DiagnosticId {
        using Result = DiagnosticId;
        auto const name{tokens_.identifier(forms_.token(field))};
        if (!forms_.is_bare(tokens_, field) ||
            std::ranges::contains(bindings, name, &Binding::name)) {
            return diagnostics_.add<DiagnosticKind::ExpectedADistinctBindingNameInForList>(
                forms_.span(tokens_, field));
        }

        RETURN_IF_ERROR(
            forms_.identifier(diagnostics_, sources_, tokens_, field, "for/list binding"));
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
    if (value.kind() != ValueKind::Syntax || !forms_.is_list(tokens_, quoted(value))) {
        return err<Result>(diagnostics_.add<DiagnosticKind::ForListRequiresListSyntax>(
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
            return err<Result>(diagnostics_.add<DiagnosticKind::ForListExpectsARowWithFields>(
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
    auto const spelling{std::format("lispb-gensym-{}", next_symbol_++)};
    auto const properties{classify_word(spelling)};

    auto& store{sources_.strings()};
    auto const text{store.intern(spelling)};

    return forms_.add_leaf(
        tokens_, tokens_.add(store, TokenKind::Symbol, text, span, {}, 0, properties.spelling));
}

auto Evaluator::materialize(FormId form, ValueId value) -> FormId {
    auto& strings{sources_.strings()};
    auto const span{forms_.span(tokens_, form)};
    auto literal = [&](TokenKind kind, std::uint32_t payload) {
        return forms_.add_leaf(tokens_, tokens_.add(strings, kind, {}, span, {}, payload));
    };

    switch (value.kind()) {
        case ValueKind::Syntax:
            return quoted(value);
        case ValueKind::String:
            return forms_.add_leaf(tokens_,
                                   tokens_.add(strings, TokenKind::String, string(value), span));
        case ValueKind::Integer:
            return literal(TokenKind::Integer, tokens_.store_literal(integer(value)));
        case ValueKind::Float32:
            return literal(TokenKind::Float32, tokens_.store_literal(float32(value)));
        case ValueKind::Float64:
            return literal(TokenKind::Float64, tokens_.store_literal(float64(value)));
        case ValueKind::Boolean:
            return literal(TokenKind::Boolean, boolean(value));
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

    if (head == LanguageKeyword::Unquote || head == LanguageKeyword::UnquoteSplicing ||
        head == LanguageKeyword::Quasiquote) {
        if (count != 2) {
            return err<Result>(diagnostics_.add<DiagnosticKind::QuotationRequiresOneOperand>(
                forms_.span(tokens_, form)));
        }

        if (head == LanguageKeyword::UnquoteSplicing && depth == 1) {
            return err<Result>(
                diagnostics_.add<DiagnosticKind::UnquoteSplicingRequiresAQuasiquotedList>(
                    forms_.span(tokens_, form)));
        }

        if (head == LanguageKeyword::Unquote && depth == 1) {
            auto operand = forms_.child(form, 1);
            auto id_result{evaluate(operand, scope)};
            RETURN_IF_ERROR(id_result);
            auto id = *id_result;

            return ok<Result>(materialize(operand, id));
        }

        depth = head == LanguageKeyword::Quasiquote ? depth + 1 : depth - 1;
    }

    std::vector<FormId> children;
    bool changed{};

    for (std::size_t i{}; i < count; ++i) {
        auto child = forms_.child(form, i);

        if (depth == 1 && forms_.head_keyword(tokens_, child) == LanguageKeyword::UnquoteSplicing) {
            if (forms_.children(child).size() != 2) {
                return err<Result>(
                    diagnostics_.add<DiagnosticKind::UnquoteSplicingRequiresOneOperand>(
                        forms_.span(tokens_, child)));
            }

            auto evaluate_result{evaluate(forms_.child(child, 1), scope)};
            RETURN_IF_ERROR(evaluate_result);
            auto const value{*evaluate_result};
            if (value.kind() != ValueKind::Syntax || !forms_.is_list(tokens_, quoted(value))) {
                return err<Result>(
                    diagnostics_.add<DiagnosticKind::UnquoteSplicingRequiresListSyntax>(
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
    if (id.kind() != ValueKind::Boolean) {
        return err<Result>(diagnostics_.add<DiagnosticKind::MustBeTrueOrFalse>(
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
            diagnostics_.add<DiagnosticKind::IsOutOfRange>(forms_.span(tokens_, form), purpose));
    }

    return ok<Result>(static_cast<int>(n.negative ? -static_cast<std::int64_t>(n.magnitude)
                                                  : static_cast<std::int64_t>(n.magnitude)));
}

}
