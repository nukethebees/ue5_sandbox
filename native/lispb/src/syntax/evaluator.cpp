#include <lispb/syntax/evaluator.h>

#include <lispb/strings.h>
#include <lispb/syntax/reader.h>
#include <lispb/syntax/syntax.h>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <format>
#include <limits>
#include <utility>

namespace lispb {
void Evaluator::clear() {
    definitions_.clear();
    macros_.clear();
    scopes_.clear();
    for (auto& origins : origins_) {
        origins.clear();
    }
    integers_.clear();
    singles_.clear();
    floats_.clear();
    booleans_.clear();
    strings_.clear();
    forms_.clear();
}
auto Evaluator::lookup(SourceFileId file, StringId name) const -> std::optional<BindingId> {
    if (file.value < scopes_.size()) {
        auto const& scope{scopes_[file.value]};
        if (auto found{scope.find(name)}; found != scope.end()) {
            return found->second;
        }
    }
    return {};
}
void Evaluator::import(SourceFileId file, BindingId id, FormId at) {
    if (scopes_.size() <= file.value) {
        scopes_.resize(file.value + 1);
    }
    auto name{binding(id).name};
    auto [existing, inserted]{scopes_[file.value].emplace(name, id)};
    if (!inserted && existing->second != id) {
        fail(at, std::format("duplicate binding '{}'", syntax_.strings().view(name)));
    }
}
auto Evaluator::bind(SourceFileId file, StringId name, BindingKind kind, FormId form) -> BindingId {
    BindingId id{static_cast<std::uint32_t>(definitions_.size())};
    definitions_.push_back({kind, name, form});
    import(file, id, form);
    return id;
}
void Evaluator::bind_macro(SourceFileId file,
                           StringId name,
                           FormId form,
                           MacroDefinition definition) {
    auto const id{bind(file, name, BindingKind::macro, form)};
    macros_.emplace(id, std::move(definition));
}
auto Evaluator::resolve(BindingId id) -> ValueId {
    auto& definition{definitions_[id.value]};
    if (definition.state == DefinitionState::resolving) {
        fail(definition.form,
             std::format("cyclic definition '{}'", syntax_.strings().view(definition.name)));
    }
    if (definition.state == DefinitionState::pending) {
        definition.state = DefinitionState::resolving;
        definition.value = evaluate(definition.form);
        definition.state = DefinitionState::resolved;
    }
    return definition.value;
}
void Evaluator::fail(FormId form, std::string_view message) const {
    syntax_.fail(syntax_.span(form), message);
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
auto Evaluator::single(ValueId id) const -> float {
    assert(id.kind() == ValueKind::single);
    return singles_[id.index()];
}
auto Evaluator::floating(ValueId id) const -> double {
    if (id.kind() == ValueKind::single) {
        return single(id);
    }
    assert(id.kind() == ValueKind::floating);
    return floats_[id.index()];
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
auto Evaluator::integer(FormId form, std::string_view purpose) -> SignedMagnitude {
    auto id = evaluate(form);
    if (id.kind() != ValueKind::integer) {
        fail(form, std::format("{} must be an integer, got {}", purpose, spelling(id)));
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
        case ValueKind::integer: {
            auto n = integer(id);
            return std::format("{}{}", n.negative ? "-" : "", n.magnitude);
        }
        case ValueKind::single:
        case ValueKind::floating: {
            auto s = id.kind() == ValueKind::single ? std::format("{}", single(id))
                                                    : std::format("{}", floating(id));
            if (!s.contains('.')) {
                s.insert(s.find_first_of("eE") == s.npos ? s.size() : s.find_first_of("eE"), ".0");
            }
            return id.kind() == ValueKind::single ? s + "f" : s;
        }
    }
    std::unreachable();
}
auto Evaluator::syntax_value(FormId form) -> ValueId {
    forms_.push_back(form);
    return append(ValueKind::syntax, form, forms_.size() - 1);
}
auto Evaluator::evaluate(FormId form, EvaluationScope const& scope) -> ValueId {
    auto store_integer = [&](SignedMagnitude n) {
        integers_.push_back(n);
        return append(ValueKind::integer, form, integers_.size() - 1);
    };
    auto store_single = [&](float n) {
        singles_.push_back(n);
        return append(ValueKind::single, form, singles_.size() - 1);
    };
    auto store_float = [&](double n) {
        floats_.push_back(n);
        return append(ValueKind::floating, form, floats_.size() - 1);
    };
    if (!syntax_.is_list(form)) {
        if (syntax_.kind(form) == TokenKind::string) {
            strings_.push_back(syntax_.text_id(form));
            return append(ValueKind::string, form, strings_.size() - 1);
        }
        if (!syntax_.is_bare(form)) {
            fail(form, "expected a numeric literal");
        }
        auto const name{syntax_.identifier(form)};
        for (auto frame{&scope}; frame; frame = frame->parent) {
            auto const found{std::ranges::find(frame->bindings, name, &Binding::name)};
            if (found != frame->bindings.end()) {
                return found->value;
            }
        }
        if (auto id{lookup(syntax_.token_span(form).file, name)};
            id && binding(*id).kind == BindingKind::value) {
            return resolve(*id);
        }
        switch (syntax_.kind(form)) {
            case TokenKind::boolean:
                booleans_.push_back(static_cast<std::uint8_t>(syntax_.payload(form)));
                return append(ValueKind::boolean, form, booleans_.size() - 1);
            case TokenKind::integer:
                return store_integer(syntax_.literal_integer(form));
            case TokenKind::single:
                return store_single(syntax_.literal_single(form));
            case TokenKind::floating:
                return store_float(syntax_.literal_double(form));
            case TokenKind::invalid_number:
                fail(form, syntax_.strings().view(StringId{syntax_.payload(form)}));
            default:
                fail(form, std::format("unbound symbol '{}'", syntax_.text(form)));
        }
    }
    auto const head{syntax_.head(form)};
    auto const count{syntax_.children(form).size()};
    auto operation = syntax_.head_keyword(form);
    if (!operation) {
        if (!head.empty()) {
            auto symbol{syntax_.child(form, 0)};
            auto id{lookup(syntax_.token_span(symbol).file, syntax_.identifier(symbol))};
            if (id && binding(*id).kind == BindingKind::macro) {
                if (macro_depth_ >= 128) {
                    fail(form, "recursive macro expansion or expansion limit exceeded");
                }
                ++macro_depth_;
                try {
                    auto value{evaluate(expand_expression(syntax_, form), scope)};
                    --macro_depth_;
                    return value;
                } catch (...) {
                    --macro_depth_;
                    throw;
                }
            }
        }
        fail(form, "unknown evaluation form");
    }
    switch (*operation) {
        case LanguageKeyword::splice:
            fail(form, "splice requires a sibling expansion context");
        case LanguageKeyword::for_list:
            return collect(form, scope);
        case LanguageKeyword::gensym: {
            if (count != 1) {
                fail(form, "gensym expects no arguments");
            }
            return syntax_value(syntax_.fresh_symbol(syntax_.span(form)));
        }
        case LanguageKeyword::let_binding: {
            if (count != 3 || !syntax_.is_list(syntax_.child(form, 1))) {
                fail(form, "expected (let ((name value) ...) body)");
            }
            auto const declarations{syntax_.child(form, 1)};
            auto const size{syntax_.children(declarations).size()};
            std::vector<Binding> bindings;
            bindings.reserve(size);
            for (std::size_t index{}; index < size; ++index) {
                auto const binding{syntax_.child(declarations, index)};
                if (syntax_.children(binding).size() != 2 ||
                    !syntax_.is_bare(syntax_.child(binding, 0))) {
                    fail(binding, "expected (name value) in let");
                }
                auto const name{syntax_.identifier(syntax_.child(binding, 0))};
                if (std::ranges::contains(bindings, name, &Binding::name)) {
                    fail(binding, "duplicate let binding");
                }
                bindings.push_back({name, evaluate(syntax_.child(binding, 1), scope)});
            }
            return evaluate(syntax_.child(form, 2), {bindings, &scope});
        }
        case LanguageKeyword::quote:
        case LanguageKeyword::quasiquote: {
            if (count != 2) {
                fail(form, "quotation requires one operand");
            }
            auto operand = syntax_.child(form, 1);
            auto result = operation == LanguageKeyword::quote ? operand : expand(operand, 1, scope);
            forms_.push_back(result);
            return append(ValueKind::syntax, form, forms_.size() - 1);
        }
        case LanguageKeyword::unquote:
            fail(form, "unquote outside quasiquote");
        case LanguageKeyword::unquote_splicing:
            fail(form, "unquote-splicing requires a quasiquoted list");
        case LanguageKeyword::add:
        case LanguageKeyword::subtract:
        case LanguageKeyword::multiply:
        case LanguageKeyword::divide:
            break;
        default:
            fail(form, "unknown evaluation form");
    }
    auto const op{*operation};
    if ((op == LanguageKeyword::subtract && count < 2) ||
        (op == LanguageKeyword::divide && count < 3)) {
        fail(form,
             std::format("{} expects at least {} operands, got {}",
                         head,
                         op == LanguageKeyword::divide ? 2 : 1,
                         count - 1));
    }
    if (count == 1) {
        return store_integer(SignedMagnitude{op == LanguageKeyword::multiply ? 1 : 0});
    }
    auto first = evaluate(syntax_.child(form, 1), scope);
    auto type = first.kind();
    if (is_floating(first)) {
        auto fold = [&](auto result) {
            using Float = decltype(result);
            if (op == LanguageKeyword::subtract && count == 2) {
                result = -result;
            }
            for (std::size_t i{2}; i < count; ++i) {
                auto const rhs{evaluate(syntax_.child(form, i), scope)};
                if (rhs.kind() != type) {
                    fail(origin(rhs),
                         std::format("incompatible operand {} for {}", spelling(rhs), head));
                }
                auto const value{static_cast<Float>(floating(rhs))};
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
                            fail(form, std::format("{} / {}: division by zero", result, value));
                        }
                        result /= value;
                        break;
                    default:
                        std::unreachable();
                }
                if (!std::isfinite(result)) {
                    fail(form, "floating result out of range");
                }
            }
            return result;
        };
        return type == ValueKind::single ? store_single(fold(single(first)))
                                         : store_float(fold(floating(first)));
    }
    if (type != ValueKind::integer) {
        fail(origin(first), std::format("expected number, got {}", spelling(first)));
    }
    auto n{integer(first)};
    if (op == LanguageKeyword::subtract && count == 2) {
        n = SignedMagnitude::from_parts(!n.negative, n.magnitude);
    }
    for (std::size_t i{2}; i < count; ++i) {
        auto const rhs{evaluate(syntax_.child(form, i), scope)};
        if (rhs.kind() != type) {
            fail(origin(rhs), std::format("incompatible operand {} for {}", spelling(rhs), head));
        }
        auto v = integer(rhs);
        auto a = n.magnitude;
        auto b = v.magnitude;
        constexpr auto max = std::numeric_limits<std::uint64_t>::max();
        if (op == LanguageKeyword::multiply || op == LanguageKeyword::divide) {
            if (op == LanguageKeyword::divide && b == 0) {
                fail(form,
                     std::format("{}{} / 0: division by zero", n.negative ? "-" : "", n.magnitude));
            }
            if (op == LanguageKeyword::multiply && b && a > max / b) {
                fail(form, std::format("{} * {} overflows", a, b));
            }
            n = SignedMagnitude::from_parts(n.negative != v.negative,
                                            op == LanguageKeyword::multiply ? a * b : a / b);
        } else {
            auto sign = v.negative != (op == LanguageKeyword::subtract);
            if (n.negative == sign) {
                if (a > max - b) {
                    fail(form,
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
auto Evaluator::collect(FormId form, EvaluationScope const& scope) -> ValueId {
    if (syntax_.children(form).size() != 3) {
        fail(form, "expected (for/list (pattern sequence) body)");
    }
    auto const clause{syntax_.child(form, 1)};
    if (syntax_.children(clause).size() != 2) {
        fail(clause, "expected (pattern sequence) in for/list");
    }
    auto const pattern{syntax_.child(clause, 0)};
    auto const destructure{syntax_.is_list(pattern)};
    std::vector<Binding> bindings;
    auto bind_name = [&](FormId field) {
        auto const name{syntax_.identifier(field)};
        if (!syntax_.is_bare(field) || std::ranges::contains(bindings, name, &Binding::name)) {
            fail(field, "expected a distinct binding name in for/list");
        }
        bindings.push_back({name, {}});
    };
    if (destructure) {
        for (auto field : syntax_.children(pattern)) {
            bind_name(field);
        }
    } else {
        bind_name(pattern);
    }

    auto const sequence{syntax_.child(clause, 1)};
    auto const value{evaluate(sequence, scope)};
    if (value.kind() != ValueKind::syntax || !syntax_.is_list(quoted(value))) {
        fail(sequence, "for/list requires list syntax");
    }

    auto const rows{quoted(value)};
    auto const count{syntax_.children(rows).size()};
    auto const body{syntax_.child(form, 2)};
    std::vector<FormId> results;
    results.reserve(count);
    for (std::size_t i{}; i < count; ++i) {
        auto const row{syntax_.child(rows, i)};
        if (destructure &&
            (!syntax_.is_list(row) || syntax_.children(row).size() != bindings.size())) {
            fail(row, std::format("for/list expects a row with {} fields", bindings.size()));
        }
        for (std::size_t j{}; j < bindings.size(); ++j) {
            bindings[j].value = syntax_value(destructure ? syntax_.child(row, j) : row);
        }
        results.push_back(materialize(body, evaluate(body, {bindings, &scope})));
    }
    return syntax_value(syntax_.add_list(syntax_.token(form), results, syntax_.closing_span(form)));
}
auto Evaluator::materialize(FormId form, ValueId value) -> FormId {
    auto const span{syntax_.span(form)};
    auto literal = [&](TokenKind kind, std::uint32_t payload) {
        return syntax_.add_leaf(syntax_.add_token(kind, {}, span, {}, payload));
    };
    switch (value.kind()) {
        case ValueKind::syntax:
            return quoted(value);
        case ValueKind::string:
            return syntax_.add_leaf(syntax_.add_token(TokenKind::string, string(value), span));
        case ValueKind::integer:
            return literal(TokenKind::integer, syntax_.store_literal(integer(value)));
        case ValueKind::single:
            return literal(TokenKind::single, syntax_.store_literal(single(value)));
        case ValueKind::floating:
            return literal(TokenKind::floating, syntax_.store_literal(floating(value)));
        case ValueKind::boolean:
            return literal(TokenKind::boolean, boolean(value));
    }
    std::unreachable();
}
auto Evaluator::expand(FormId form, unsigned depth, EvaluationScope const& scope) -> FormId {
    if (!syntax_.is_list(form)) {
        return form;
    }
    auto const head{syntax_.head_keyword(form)};
    auto const count{syntax_.children(form).size()};
    if (head == LanguageKeyword::unquote || head == LanguageKeyword::unquote_splicing ||
        head == LanguageKeyword::quasiquote) {
        if (count != 2) {
            fail(form, "quotation requires one operand");
        }
        if (head == LanguageKeyword::unquote_splicing && depth == 1) {
            fail(form, "unquote-splicing requires a quasiquoted list");
        }
        if (head == LanguageKeyword::unquote && depth == 1) {
            auto operand = syntax_.child(form, 1);
            auto id = evaluate(operand, scope);
            return materialize(operand, id);
        }
        depth = head == LanguageKeyword::quasiquote ? depth + 1 : depth - 1;
    }
    std::vector<FormId> children;
    bool changed{};

    for (std::size_t i{}; i < count; ++i) {
        auto child = syntax_.child(form, i);
        if (depth == 1 && syntax_.head_keyword(child) == LanguageKeyword::unquote_splicing) {
            if (syntax_.children(child).size() != 2) {
                fail(child, "unquote-splicing requires one operand");
            }
            auto const value{evaluate(syntax_.child(child, 1), scope)};
            if (value.kind() != ValueKind::syntax || !syntax_.is_list(quoted(value))) {
                fail(child, "unquote-splicing requires list syntax");
            }
            if (!changed) {
                children.append_range(syntax_.children(form).first(i));
                changed = true;
            }
            children.append_range(syntax_.children(quoted(value)));
            continue;
        }
        auto expanded = expand(child, depth, scope);
        if (child != expanded && !changed) {
            children.reserve(count);
            children.append_range(syntax_.children(form).first(i));
            changed = true;
        }
        if (changed) {
            children.push_back(expanded);
        }
    }
    return changed ? syntax_.add_list(syntax_.token(form), children, syntax_.closing_span(form))
                   : form;
}
auto Evaluator::boolean(FormId const form, std::string_view const purpose) -> bool {
    auto const id{evaluate(form)};
    if (id.kind() != ValueKind::boolean) {
        fail(form, std::format("{} must be 'true' or 'false'", purpose));
    }
    return boolean(id);
}

auto Evaluator::bounded_integer(FormId const form, std::string_view const purpose) -> int {
    auto const n{integer(form, purpose)};
    auto const max{static_cast<std::uint64_t>(std::numeric_limits<int>::max())};
    if (n.magnitude > max + static_cast<unsigned>(n.negative)) {
        fail(form, std::format("{} is out of range", purpose));
    }
    return static_cast<int>(n.negative ? -static_cast<std::int64_t>(n.magnitude)
                                       : static_cast<std::int64_t>(n.magnitude));
}

auto Evaluator::number(FormId const form, std::string_view const purpose) -> double {
    auto const id{evaluate(form)};
    if (!is_floating(id)) {
        fail(form, std::format("{} requires a float, got {}", purpose, spelling(id)));
    }
    return floating(id);
}

}
