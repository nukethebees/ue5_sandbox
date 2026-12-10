#include <codegen/sexpr/evaluator.h>

#include <codegen/schema/semantic_form.h>
#include <codegen/sexpr/parser.h>
#include <codegen/sexpr/reader.h>
#include <codegen/sexpr/syntax.h>
#include <lispb/strings.h>

#include <algorithm>
#include <cassert>
#include <charconv>
#include <cmath>
#include <format>
#include <limits>
#include <utility>

namespace lispb::codegen::sexpr {
void Evaluator::clear() {
    embedded_.clear();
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
    Parser{syntax_}.fail(syntax_.span(form), message);
}
auto Evaluator::append(ValueKind kind, FormId origin, std::size_t index) -> ValueId {
    auto& origins{origins_[static_cast<std::size_t>(kind)]};
    assert(origins.size() == index);
    origins.push_back(origin);
    return ValueId{static_cast<std::uint32_t>(index), kind};
}
auto Evaluator::integer(ValueId id) const -> SignedMagnitude {
    assert(kind(id) == ValueKind::integer);
    return integers_[id.index()];
}
auto Evaluator::single(ValueId id) const -> float {
    assert(kind(id) == ValueKind::single);
    return singles_[id.index()];
}
auto Evaluator::floating(ValueId id) const -> double {
    if (kind(id) == ValueKind::single) {
        return single(id);
    }
    assert(kind(id) == ValueKind::floating);
    return floats_[id.index()];
}
auto Evaluator::boolean(ValueId id) const -> bool {
    assert(kind(id) == ValueKind::boolean);
    return booleans_[id.index()] != 0;
}
auto Evaluator::string(ValueId id) const -> StringId {
    assert(kind(id) == ValueKind::string);
    return strings_[id.index()];
}
auto Evaluator::quoted(ValueId id) const -> FormId {
    assert(kind(id) == ValueKind::syntax);
    return forms_[id.index()];
}
auto Evaluator::integer(FormId form, std::string_view purpose) -> SignedMagnitude {
    auto id = evaluate(form);
    if (kind(id) != ValueKind::integer) {
        fail(form, std::format("{} must be an integer, got {}", purpose, spelling(id)));
    }
    return integer(id);
}
auto Evaluator::spelling(ValueId id) const -> std::string {
    switch (kind(id)) {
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
            auto s = kind(id) == ValueKind::single ? std::format("{}", single(id))
                                                   : std::format("{}", floating(id));
            if (!s.contains('.')) {
                s.insert(s.find_first_of("eE") == s.npos ? s.size() : s.find_first_of("eE"), ".0");
            }
            return kind(id) == ValueKind::single ? s + "f" : s;
        }
    }
    std::unreachable();
}
auto Evaluator::syntax_value(FormId form) -> ValueId {
    forms_.push_back(form);
    return append(ValueKind::syntax, form, forms_.size() - 1);
}
auto Evaluator::evaluate(FormId form, EvaluationScope const& scope) -> ValueId {
    if (auto const value{embedded_value(form)}) {
        return *value;
    }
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
        if (syntax_.kind(form) != TokenKind::atom) {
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
        auto digits = syntax_.text(form);
        if (digits == "true" || digits == "false") {
            booleans_.push_back(digits == "true");
            return append(ValueKind::boolean, form, booleans_.size() - 1);
        }
        if (digits.empty() ||
            !((digits.front() >= '0' && digits.front() <= '9') || digits.front() == '-' ||
              digits.front() == '+' || digits.front() == '.')) {
            fail(form, std::format("unbound symbol '{}'", digits));
        }
        auto negative = digits.starts_with('-');
        if (negative || digits.starts_with('+')) {
            digits.remove_prefix(1);
        }
        if (digits.contains('.') && digits.ends_with('f')) {
            digits.remove_suffix(1);
            float n{};
            auto const [end,
                        error]{std::from_chars(digits.data(), digits.data() + digits.size(), n)};
            if (error != std::errc{} || end != digits.data() + digits.size() || !std::isfinite(n) ||
                digits.starts_with('-')) {
                fail(form, "expected a finite single-precision float");
            }
            return store_single(negative ? -n : n);
        }
        if (digits.contains('.')) {
            double n{};
            auto [end, ec] = std::from_chars(digits.data(), digits.data() + digits.size(), n);
            if (ec != std::errc{} || end != digits.data() + digits.size() || !std::isfinite(n) ||
                n < 0 || digits.starts_with('-')) {
                fail(form, "expected a finite float");
            }
            return store_float(negative ? -n : n);
        }
        int base{10};
        if (digits.starts_with("0x") || digits.starts_with("0X")) {
            base = 16;
            digits.remove_prefix(2);
        } else if (digits.starts_with('0')) {
            base = 8;
        }
        std::uint64_t magnitude{};
        auto [end, ec] =
            std::from_chars(digits.data(), digits.data() + digits.size(), magnitude, base);
        if (ec == std::errc::result_out_of_range) {
            fail(form, "integer literal out of range");
        }
        if (ec != std::errc{} || end != digits.data() + digits.size()) {
            fail(form, "expected an integer or decimal-point float");
        }
        return store_integer(SignedMagnitude::from_parts(negative, magnitude));
    }
    auto const head{syntax_.head(form)};
    auto const count{syntax_.children(form).size()};
    auto operation = try_parse_serialized_semantic_form(head);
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
        case SemanticForm::splice:
            fail(form, "splice requires a sibling expansion context");
        case SemanticForm::for_list:
            return collect(form, scope);
        case SemanticForm::gensym: {
            if (count != 1) {
                fail(form, "gensym expects no arguments");
            }
            return syntax_value(syntax_.fresh_symbol(syntax_.span(form)));
        }
        case SemanticForm::let_binding: {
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
                    syntax_.kind(syntax_.child(binding, 0)) != TokenKind::atom) {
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
        case SemanticForm::quote:
        case SemanticForm::quasiquote: {
            if (count != 2) {
                fail(form, "quotation requires one operand");
            }
            auto operand = syntax_.child(form, 1);
            auto result = head == "quote" ? operand : expand(operand, 1, scope);
            forms_.push_back(result);
            return append(ValueKind::syntax, form, forms_.size() - 1);
        }
        case SemanticForm::unquote:
            fail(form, "unquote outside quasiquote");
        case SemanticForm::unquote_splicing:
            fail(form, "unquote-splicing requires a quasiquoted list");
        default:
            break;
    }
    auto const op{head.front()};
    if ((op == '-' && count < 2) || (op == '/' && count < 3)) {
        fail(form,
             std::format(
                 "{} expects at least {} operands, got {}", op, op == '/' ? 2 : 1, count - 1));
    }
    if (count == 1) {
        return store_integer(SignedMagnitude{op == '*' ? 1 : 0});
    }
    auto first = evaluate(syntax_.child(form, 1), scope);
    auto type = kind(first);
    if (is_floating(first)) {
        auto fold = [&](auto result) {
            using Float = decltype(result);
            if (op == '-' && count == 2) {
                result = -result;
            }
            for (std::size_t i{2}; i < count; ++i) {
                auto const rhs{evaluate(syntax_.child(form, i), scope)};
                if (kind(rhs) != type) {
                    fail(origin(rhs),
                         std::format("incompatible operand {} for {}", spelling(rhs), op));
                }
                auto const value{static_cast<Float>(floating(rhs))};
                switch (op) {
                    case '+':
                        result += value;
                        break;
                    case '-':
                        result -= value;
                        break;
                    case '*':
                        result *= value;
                        break;
                    case '/':
                        if (value == 0) {
                            fail(form, std::format("{} / {}: division by zero", result, value));
                        }
                        result /= value;
                        break;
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
    if (op == '-' && count == 2) {
        n = SignedMagnitude::from_parts(!n.negative, n.magnitude);
    }
    for (std::size_t i{2}; i < count; ++i) {
        auto const rhs{evaluate(syntax_.child(form, i), scope)};
        if (kind(rhs) != type) {
            fail(origin(rhs), std::format("incompatible operand {} for {}", spelling(rhs), op));
        }
        auto v = integer(rhs);
        auto a = n.magnitude;
        auto b = v.magnitude;
        constexpr auto max = std::numeric_limits<std::uint64_t>::max();
        if (op == '*' || op == '/') {
            if (op == '/' && b == 0) {
                fail(form,
                     std::format("{}{} / 0: division by zero", n.negative ? "-" : "", n.magnitude));
            }
            if (op == '*' && b && a > max / b) {
                fail(form, std::format("{} * {} overflows", a, b));
            }
            n = SignedMagnitude::from_parts(n.negative != v.negative, op == '*' ? a * b : a / b);
        } else {
            auto sign = v.negative != (op == '-');
            if (n.negative == sign) {
                if (a > max - b) {
                    fail(form,
                         std::format(
                             "integer overflow applying {} to magnitudes {} and {}", op, a, b));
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
        if (syntax_.kind(field) != TokenKind::atom ||
            std::ranges::contains(bindings, name, &Binding::name)) {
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
    if (kind(value) != ValueKind::syntax || !syntax_.is_list(quoted(value))) {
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
auto Evaluator::embedded_value(FormId form) const -> std::optional<ValueId> {
    auto const found{embedded_.find(syntax_.token(form))};
    return found == embedded_.end() ? std::nullopt : std::optional{found->second};
}
auto Evaluator::materialize(FormId form, ValueId value) -> FormId {
    if (kind(value) == ValueKind::syntax) {
        return quoted(value);
    }
    auto const is_string{kind(value) == ValueKind::string};
    auto const token{syntax_.add_token(is_string ? TokenKind::string : TokenKind::atom,
                                       is_string ? string(value) : StringId{},
                                       syntax_.span(form))};
    embedded_.emplace(token, value);
    return syntax_.add_leaf(token);
}
auto Evaluator::expand(FormId form, unsigned depth, EvaluationScope const& scope) -> FormId {
    if (!syntax_.is_list(form)) {
        return form;
    }
    auto const head{syntax_.head(form)};
    auto const count{syntax_.children(form).size()};
    if (head == "unquote" || head == "unquote-splicing" || head == "quasiquote") {
        if (count != 2) {
            fail(form, "quotation requires one operand");
        }
        if (head == "unquote-splicing" && depth == 1) {
            fail(form, "unquote-splicing requires a quasiquoted list");
        }
        if (head == "unquote" && depth == 1) {
            auto operand = syntax_.child(form, 1);
            auto id = evaluate(operand, scope);
            return materialize(operand, id);
        }
        depth = head == "quasiquote" ? depth + 1 : depth - 1;
    }
    std::vector<FormId> children;
    bool changed{};

    for (std::size_t i{}; i < count; ++i) {
        auto child = syntax_.child(form, i);
        if (depth == 1 && syntax_.head(child) == "unquote-splicing") {
            if (syntax_.children(child).size() != 2) {
                fail(child, "unquote-splicing requires one operand");
            }
            auto const value{evaluate(syntax_.child(child, 1), scope)};
            if (kind(value) != ValueKind::syntax || !syntax_.is_list(quoted(value))) {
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
}
