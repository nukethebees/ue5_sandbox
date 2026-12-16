#include <lispb/syntax/evaluator.h>

#include <lispb/strings.h>
#include <lispb/syntax/lexer.h>
#include <lispb/syntax/reader.h>
#include <lispb/syntax/syntax.h>
#include <lispb/syntax/tokens.h>
#include <lispb/token_kind.h>

#include <algorithm>
#include <cassert>
#include <cmath>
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
void Evaluator::import(Syntax& syntax, SourceFileId file, BindingId id, FormId at) {
    if (scopes_.size() <= file.value) {
        scopes_.resize(file.value + 1);
    }
    auto name{binding(id).name};
    auto [existing, inserted]{scopes_[file.value].emplace(name, id)};
    if (!inserted && existing->second != id) {
        fail(syntax, at, std::format("duplicate binding '{}'", syntax.strings().view(name)));
    }
}
auto
    Evaluator::bind(Syntax& syntax, SourceFileId file, StringId name, BindingKind kind, FormId form)
        -> BindingId {
    BindingId id{static_cast<std::uint32_t>(definitions_.size())};
    definitions_.push_back({kind, name, form});
    import(syntax, file, id, form);
    return id;
}
void Evaluator::bind_macro(
    Syntax& syntax, SourceFileId file, StringId name, FormId form, MacroDefinition definition) {
    auto const id{bind(syntax, file, name, BindingKind::macro, form)};
    macros_.emplace(id, std::move(definition));
}
auto Evaluator::resolve(Syntax& syntax, BindingId id) -> ValueId {
    auto& definition{definitions_[id.value]};
    if (definition.state == DefinitionState::resolving) {
        fail(syntax,
             definition.form,
             std::format("cyclic definition '{}'", syntax.strings().view(definition.name)));
    }
    if (definition.state == DefinitionState::pending) {
        definition.state = DefinitionState::resolving;
        definition.value = evaluate(syntax, definition.form);
        definition.state = DefinitionState::resolved;
    }
    return definition.value;
}
void Evaluator::fail(Syntax& syntax, FormId form, std::string_view message) const {
    syntax.fail(syntax.span(form), message);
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
    return forms_[id.index()];
}
auto Evaluator::integer(Syntax& syntax, FormId form, std::string_view purpose) -> SignedMagnitude {
    auto id = evaluate(syntax, form);
    if (id.kind() != ValueKind::integer) {
        fail(syntax, form, std::format("{} must be an integer, got {}", purpose, spelling(id)));
    }
    return integer(id);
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
    forms_.push_back(form);
    return append(ValueKind::syntax, form, forms_.size() - 1);
}
auto Evaluator::evaluate(Syntax& syntax, FormId form, EvaluationScope const& scope) -> ValueId {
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
    if (!syntax.is_list(form)) {
        switch (syntax.kind(form)) {
            case TokenKind::string:
                strings_.push_back(syntax.text_id(form));
                return append(ValueKind::string, form, strings_.size() - 1);
            case TokenKind::boolean:
                booleans_.push_back(static_cast<std::uint8_t>(syntax.payload(form)));
                return append(ValueKind::boolean, form, booleans_.size() - 1);
            case TokenKind::integer:
                return store_integer(syntax.literal_integer(form));
            case TokenKind::float32:
                return store_float32(syntax.literal_float32(form));
            case TokenKind::float64:
                return store_float64(syntax.literal_float64(form));
            case TokenKind::symbol: {
                auto const name{syntax.identifier(form)};
                for (auto frame{&scope}; frame; frame = frame->parent) {
                    auto const found{std::ranges::find(frame->bindings, name, &Binding::name)};
                    if (found != frame->bindings.end()) {
                        return found->value;
                    }
                }

                if (auto id{lookup(syntax.token_span(form).file, name)};
                    id && binding(*id).kind == BindingKind::value) {
                    return resolve(syntax, *id);
                }
                fail(syntax, form, std::format("unbound symbol '{}'", syntax.text(form)));
            }
            default:
                fail(syntax, form, "expected a numeric literal");
        }
    }
    auto const head{syntax.head(form)};
    auto const count{syntax.children(form).size()};
    auto operation = syntax.head_keyword(form);
    if (!operation || !is_evaluation_form(*operation)) {
        if (!head.empty()) {
            auto symbol{syntax.child(form, 0)};
            auto id{lookup(syntax.token_span(symbol).file, syntax.identifier(symbol))};
            if (id && binding(*id).kind == BindingKind::macro) {
                if (macro_depth_ >= 128) {
                    fail(syntax, form, "recursive macro expansion or expansion limit exceeded");
                }
                ++macro_depth_;
                try {
                    auto value{evaluate(syntax, expand_expression(syntax, *this, form), scope)};
                    --macro_depth_;
                    return value;
                } catch (...) {
                    --macro_depth_;
                    throw;
                }
            }
        }
        fail(syntax, form, "unknown evaluation form");
    }
    switch (*operation) {
        case LanguageKeyword::splice:
            fail(syntax, form, "splice requires a sibling expansion context");
        case LanguageKeyword::for_list:
            return collect(syntax, form, scope);
        case LanguageKeyword::gensym: {
            if (count != 1) {
                fail(syntax, form, "gensym expects no arguments");
            }
            return syntax_value(fresh_symbol(syntax, syntax.span(form)));
        }
        case LanguageKeyword::let_binding: {
            if (count != 3 || !syntax.is_list(syntax.child(form, 1))) {
                fail(syntax, form, "expected (let ((name value) ...) body)");
            }
            auto const declarations{syntax.child(form, 1)};
            auto const size{syntax.children(declarations).size()};
            std::vector<Binding> bindings;
            bindings.reserve(size);
            for (std::size_t index{}; index < size; ++index) {
                auto const binding{syntax.child(declarations, index)};
                if (syntax.children(binding).size() != 2 ||
                    !syntax.is_bare(syntax.child(binding, 0))) {
                    fail(syntax, binding, "expected (name value) in let");
                }
                auto const name{syntax.identifier(syntax.child(binding, 0))};
                if (std::ranges::contains(bindings, name, &Binding::name)) {
                    fail(syntax, binding, "duplicate let binding");
                }
                bindings.push_back({name, evaluate(syntax, syntax.child(binding, 1), scope)});
            }
            return evaluate(syntax, syntax.child(form, 2), {bindings, &scope});
        }
        case LanguageKeyword::quote:
        case LanguageKeyword::quasiquote: {
            if (count != 2) {
                fail(syntax, form, "quotation requires one operand");
            }
            auto operand = syntax.child(form, 1);
            auto result =
                operation == LanguageKeyword::quote ? operand : expand(syntax, operand, 1, scope);
            forms_.push_back(result);
            return append(ValueKind::syntax, form, forms_.size() - 1);
        }
        case LanguageKeyword::unquote:
            fail(syntax, form, "unquote outside quasiquote");
        case LanguageKeyword::unquote_splicing:
            fail(syntax, form, "unquote-splicing requires a quasiquoted list");
        case LanguageKeyword::add:
        case LanguageKeyword::subtract:
        case LanguageKeyword::multiply:
        case LanguageKeyword::divide:
            break;
        default:
            fail(syntax, form, "unknown evaluation form");
    }
    auto const op{*operation};
    if ((op == LanguageKeyword::subtract && count < 2) ||
        (op == LanguageKeyword::divide && count < 3)) {
        fail(syntax,
             form,
             std::format("{} expects at least {} operands, got {}",
                         head,
                         op == LanguageKeyword::divide ? 2 : 1,
                         count - 1));
    }
    if (count == 1) {
        return store_integer(SignedMagnitude{op == LanguageKeyword::multiply ? 1 : 0});
    }
    auto first = evaluate(syntax, syntax.child(form, 1), scope);
    auto type = first.kind();
    if (is_float(first)) {
        auto fold = [&](auto result) {
            using Float = decltype(result);
            if (op == LanguageKeyword::subtract && count == 2) {
                result = -result;
            }
            for (std::size_t i{2}; i < count; ++i) {
                auto const rhs{evaluate(syntax, syntax.child(form, i), scope)};
                if (rhs.kind() != type) {
                    fail(syntax,
                         origin(rhs),
                         std::format("incompatible operand {} for {}", spelling(rhs), head));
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
                            fail(syntax,
                                 form,
                                 std::format("{} / {}: division by zero", result, value));
                        }
                        result /= value;
                        break;
                    default:
                        std::unreachable();
                }
                if (!std::isfinite(result)) {
                    fail(syntax, form, "floating result out of range");
                }
            }
            return result;
        };
        return type == ValueKind::float32 ? store_float32(fold(float32(first)))
                                          : store_float64(fold(float64(first)));
    }
    if (type != ValueKind::integer) {
        fail(syntax, origin(first), std::format("expected number, got {}", spelling(first)));
    }
    auto n{integer(first)};
    if (op == LanguageKeyword::subtract && count == 2) {
        n = SignedMagnitude::from_parts(!n.negative, n.magnitude);
    }
    for (std::size_t i{2}; i < count; ++i) {
        auto const rhs{evaluate(syntax, syntax.child(form, i), scope)};
        if (rhs.kind() != type) {
            fail(syntax,
                 origin(rhs),
                 std::format("incompatible operand {} for {}", spelling(rhs), head));
        }
        auto v = integer(rhs);
        auto a = n.magnitude;
        auto b = v.magnitude;
        constexpr auto max = std::numeric_limits<std::uint64_t>::max();
        if (op == LanguageKeyword::multiply || op == LanguageKeyword::divide) {
            if (op == LanguageKeyword::divide && b == 0) {
                fail(syntax,
                     form,
                     std::format("{}{} / 0: division by zero", n.negative ? "-" : "", n.magnitude));
            }
            if (op == LanguageKeyword::multiply && b && a > max / b) {
                fail(syntax, form, std::format("{} * {} overflows", a, b));
            }
            n = SignedMagnitude::from_parts(n.negative != v.negative,
                                            op == LanguageKeyword::multiply ? a * b : a / b);
        } else {
            auto sign = v.negative != (op == LanguageKeyword::subtract);
            if (n.negative == sign) {
                if (a > max - b) {
                    fail(syntax,
                         form,
                         std::format(
                             "integer overflow applying {} to magnitudes {} and {}", head, a, b));
                }
                n = SignedMagnitude::from_parts(sign, a + b);
            } else {
                n = SignedMagnitude::from_parts(a > b ? n.negative : sign, a > b ? a - b : b - a);
            }
        }
    }
    return store_integer(n);
}
auto Evaluator::collect(Syntax& syntax, FormId form, EvaluationScope const& scope) -> ValueId {
    if (syntax.children(form).size() != 3) {
        fail(syntax, form, "expected (for/list (pattern sequence) body)");
    }
    auto const clause{syntax.child(form, 1)};
    if (syntax.children(clause).size() != 2) {
        fail(syntax, clause, "expected (pattern sequence) in for/list");
    }
    auto const pattern{syntax.child(clause, 0)};
    auto const destructure{syntax.is_list(pattern)};
    std::vector<Binding> bindings;
    auto bind_name = [&](FormId field) {
        auto const name{syntax.identifier(field)};
        if (!syntax.is_bare(field) || std::ranges::contains(bindings, name, &Binding::name)) {
            fail(syntax, field, "expected a distinct binding name in for/list");
        }
        bindings.push_back({name, {}});
    };
    if (destructure) {
        for (auto field : syntax.children(pattern)) {
            bind_name(field);
        }
    } else {
        bind_name(pattern);
    }

    auto const sequence{syntax.child(clause, 1)};
    auto const value{evaluate(syntax, sequence, scope)};
    if (value.kind() != ValueKind::syntax || !syntax.is_list(quoted(value))) {
        fail(syntax, sequence, "for/list requires list syntax");
    }

    auto const rows{quoted(value)};
    auto const count{syntax.children(rows).size()};
    auto const body{syntax.child(form, 2)};
    std::vector<FormId> results;
    results.reserve(count);
    for (std::size_t i{}; i < count; ++i) {
        auto const row{syntax.child(rows, i)};
        if (destructure &&
            (!syntax.is_list(row) || syntax.children(row).size() != bindings.size())) {
            fail(
                syntax, row, std::format("for/list expects a row with {} fields", bindings.size()));
        }
        for (std::size_t j{}; j < bindings.size(); ++j) {
            bindings[j].value = syntax_value(destructure ? syntax.child(row, j) : row);
        }
        results.push_back(materialize(syntax, body, evaluate(syntax, body, {bindings, &scope})));
    }
    return syntax_value(syntax.add_list(syntax.token(form), results, syntax.closing_span(form)));
}
auto Evaluator::fresh_symbol(Syntax& syntax, SourceSpan const span) -> FormId {
    auto const spelling{std::format("lispb_gensym_{}", next_symbol_++)};
    auto properties{classify_word(spelling)};
    properties.spelling.set_macro_name(false);
    auto& store{syntax.strings()};
    auto const text{store.intern(spelling)};
    return syntax.add_leaf(
        syntax.tokens().add(store, TokenKind::symbol, text, span, {}, 0, properties.spelling));
}

auto Evaluator::materialize(Syntax& syntax, FormId form, ValueId value) -> FormId {
    auto& tokens{syntax.tokens()};
    auto& strings{syntax.strings()};
    auto const span{syntax.span(form)};
    auto literal = [&](TokenKind kind, std::uint32_t payload) {
        return syntax.add_leaf(tokens.add(strings, kind, {}, span, {}, payload));
    };
    switch (value.kind()) {
        case ValueKind::syntax:
            return quoted(value);
        case ValueKind::string:
            return syntax.add_leaf(tokens.add(strings, TokenKind::string, string(value), span));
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
auto Evaluator::expand(Syntax& syntax, FormId form, unsigned depth, EvaluationScope const& scope)
    -> FormId {
    if (!syntax.is_list(form)) {
        return form;
    }
    auto const head{syntax.head_keyword(form)};
    auto const count{syntax.children(form).size()};
    if (head == LanguageKeyword::unquote || head == LanguageKeyword::unquote_splicing ||
        head == LanguageKeyword::quasiquote) {
        if (count != 2) {
            fail(syntax, form, "quotation requires one operand");
        }
        if (head == LanguageKeyword::unquote_splicing && depth == 1) {
            fail(syntax, form, "unquote-splicing requires a quasiquoted list");
        }
        if (head == LanguageKeyword::unquote && depth == 1) {
            auto operand = syntax.child(form, 1);
            auto id = evaluate(syntax, operand, scope);
            return materialize(syntax, operand, id);
        }
        depth = head == LanguageKeyword::quasiquote ? depth + 1 : depth - 1;
    }
    std::vector<FormId> children;
    bool changed{};

    for (std::size_t i{}; i < count; ++i) {
        auto child = syntax.child(form, i);
        if (depth == 1 && syntax.head_keyword(child) == LanguageKeyword::unquote_splicing) {
            if (syntax.children(child).size() != 2) {
                fail(syntax, child, "unquote-splicing requires one operand");
            }
            auto const value{evaluate(syntax, syntax.child(child, 1), scope)};
            if (value.kind() != ValueKind::syntax || !syntax.is_list(quoted(value))) {
                fail(syntax, child, "unquote-splicing requires list syntax");
            }
            if (!changed) {
                children.append_range(syntax.children(form).first(i));
                changed = true;
            }
            children.append_range(syntax.children(quoted(value)));
            continue;
        }
        auto expanded = expand(syntax, child, depth, scope);
        if (child != expanded && !changed) {
            children.reserve(count);
            children.append_range(syntax.children(form).first(i));
            changed = true;
        }
        if (changed) {
            children.push_back(expanded);
        }
    }
    return changed ? syntax.add_list(syntax.token(form), children, syntax.closing_span(form))
                   : form;
}
auto Evaluator::boolean(Syntax& syntax, FormId const form, std::string_view const purpose) -> bool {
    auto const id{evaluate(syntax, form)};
    if (id.kind() != ValueKind::boolean) {
        fail(syntax, form, std::format("{} must be 'true' or 'false'", purpose));
    }
    return boolean(id);
}

auto Evaluator::bounded_integer(Syntax& syntax, FormId const form, std::string_view const purpose)
    -> int {
    auto const n{integer(syntax, form, purpose)};
    auto const max{static_cast<std::uint64_t>(std::numeric_limits<int>::max())};
    if (n.magnitude > max + static_cast<unsigned>(n.negative)) {
        fail(syntax, form, std::format("{} is out of range", purpose));
    }
    return static_cast<int>(n.negative ? -static_cast<std::int64_t>(n.magnitude)
                                       : static_cast<std::int64_t>(n.magnitude));
}

auto Evaluator::number(Syntax& syntax, FormId const form, std::string_view const purpose)
    -> double {
    auto const id{evaluate(syntax, form)};
    if (!is_float(id)) {
        fail(syntax, form, std::format("{} requires a float, got {}", purpose, spelling(id)));
    }
    return float_as_double(id);
}

}
