#include <codegen/sexpr/evaluator.h>

#include <codegen/schema/semantic_form.h>
#include <codegen/sexpr/parser.h>
#include <codegen/sexpr/syntax.h>
#include <lispb/strings.h>

#include <cassert>
#include <charconv>
#include <cmath>
#include <format>
#include <limits>
#include <utility>

namespace lispb::codegen::sexpr {
void Evaluator::clear() {
    kinds_.clear();
    origins_.clear();
    indices_.clear();
    integers_.clear();
    floats_.clear();
    forms_.clear();
}
void Evaluator::fail(FormId form, std::string_view message) const {
    Parser{syntax_}.fail(syntax_.span(form), message);
}
auto Evaluator::append(ValueKind kind, FormId origin, std::size_t index) -> ValueId {
    ValueId id{static_cast<std::uint32_t>(kinds_.size())};
    kinds_.push_back(kind);
    origins_.push_back(origin);
    indices_.push_back(index);
    return id;
}
auto Evaluator::integer(ValueId id) const -> SignedMagnitude {
    assert(kind(id) == ValueKind::integer);
    return integers_[indices_[id.value]];
}
auto Evaluator::floating(ValueId id) const -> double {
    assert(kind(id) == ValueKind::floating);
    return floats_[indices_[id.value]];
}
auto Evaluator::quoted(ValueId id) const -> FormId {
    assert(kind(id) == ValueKind::syntax);
    return forms_[indices_[id.value]];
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
        case ValueKind::syntax:
            return "quoted syntax";
        case ValueKind::integer: {
            auto n = integer(id);
            return std::format("{}{}", n.negative ? "-" : "", n.magnitude);
        }
        case ValueKind::floating: {
            auto s = std::format("{}", floating(id));
            if (!s.contains('.')) {
                s.insert(s.find_first_of("eE") == s.npos ? s.size() : s.find_first_of("eE"), ".0");
            }
            return s;
        }
    }
    std::unreachable();
}
auto Evaluator::evaluate(FormId form) -> ValueId {
    auto store_integer = [&](SignedMagnitude n) {
        integers_.push_back(n);
        return append(ValueKind::integer, form, integers_.size() - 1);
    };
    auto store_float = [&](double n) {
        floats_.push_back(n);
        return append(ValueKind::floating, form, floats_.size() - 1);
    };
    if (!syntax_.is_list(form)) {
        if (syntax_.kind(form) != TokenKind::atom) {
            fail(form, "expected a numeric literal");
        }
        auto digits = syntax_.text(form);
        auto negative = digits.starts_with('-');
        if (negative || digits.starts_with('+')) {
            digits.remove_prefix(1);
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
        fail(form, "unknown evaluation form");
    }
    switch (*operation) {
        case SemanticForm::quote:
        case SemanticForm::quasiquote: {
            if (count != 2) {
                fail(form, "quotation requires one operand");
            }
            auto operand = syntax_.child(form, 1);
            auto result = head == "quote" ? operand : expand(operand, 1);
            forms_.push_back(result);
            return append(ValueKind::syntax, form, forms_.size() - 1);
        }
        case SemanticForm::unquote:
            fail(form, "unquote outside quasiquote");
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
    auto first = evaluate(syntax_.child(form, 1));
    auto type = kind(first);
    if (type == ValueKind::syntax) {
        fail(origin(first), "expected number, got quoted syntax");
    }
    auto n = type == ValueKind::integer ? integer(first) : SignedMagnitude{};
    double f = type == ValueKind::floating ? floating(first) : 0.;
    if (op == '-' && count == 2) {
        n = SignedMagnitude::from_parts(!n.negative, n.magnitude);
        f = -f;
    }
    for (std::size_t i = 2; i < count; ++i) {
        auto rhs = evaluate(syntax_.child(form, i));
        if (kind(rhs) != type) {
            fail(origin(rhs), std::format("incompatible operand {} for {}", spelling(rhs), op));
        }
        if (type == ValueKind::floating) {
            auto v = floating(rhs);
            switch (op) {
                case '+':
                    f += v;
                    break;
                case '-':
                    f -= v;
                    break;
                case '*':
                    f *= v;
                    break;
                case '/':
                    if (v == 0) {
                        fail(form, std::format("{} / {}: division by zero", f, v));
                    }
                    f /= v;
                    break;
            }
            if (!std::isfinite(f)) {
                fail(form, "floating result out of range");
            }
            continue;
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
    return type == ValueKind::integer ? store_integer(n) : store_float(f);
}
auto Evaluator::expand_target(FormId form) -> FormId {
    if (!syntax_.is_list(form)) {
        return form;
    }
    auto const head{syntax_.head(form)};
    if (head == "quote" || head == "quasiquote" || head == "unquote") {
        return quoted(evaluate(form));
    }
    return form;
}
auto Evaluator::expand(FormId form, unsigned depth) -> FormId {
    if (!syntax_.is_list(form)) {
        return form;
    }
    auto const head{syntax_.head(form)};
    auto const count{syntax_.children(form).size()};
    if (head == "unquote" || head == "quasiquote") {
        if (count != 2) {
            fail(form, "quotation requires one operand");
        }
        if (head == "unquote" && depth == 1) {
            auto operand = syntax_.child(form, 1);
            auto id = evaluate(operand);
            if (kind(id) == ValueKind::syntax) {
                return quoted(id);
            }
            auto text = syntax_.strings().intern(spelling(id));
            return syntax_.add_leaf(
                syntax_.add_token(TokenKind::atom, text, syntax_.span(operand)));
        }
        depth = head == "quasiquote" ? depth + 1 : depth - 1;
    }
    std::vector<FormId> children;

    for (std::size_t i{}; i < count; ++i) {
        auto child = syntax_.child(form, i);
        auto expanded = expand(child, depth);
        if (child != expanded && children.empty()) {
            children.reserve(count);
            children.append_range(syntax_.children(form).first(i));
        }
        if (child != expanded || !children.empty()) {
            children.push_back(expanded);
        }
    }
    return !children.empty()
             ? syntax_.add_list(syntax_.token(form), children, syntax_.closing_span(form))
             : form;
}
}
