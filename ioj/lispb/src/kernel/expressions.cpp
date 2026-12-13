#include <lispb/kernel/expressions.h>

#include <lispb/indices.h>
#include <lispb/kernel/binary_operator.h>
#include <lispb/kernel/constant_kind.h>
#include <lispb/kernel/expression_id.h>
#include <lispb/kernel/expression_kind.h>
#include <lispb/kernel/indices.h>
#include <lispb/strings.h>
#include <lispb/syntax/source_span.h>

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

namespace lispb::kernel {

auto Expressions::operand(ExpressionId const id) const -> OperandId {
    assert(id.kind() == ExpressionKind::reference);
    return reference_operands_[id.index()];
}
auto Expressions::integer(ExpressionId id) const -> lispb::SignedMagnitude {
    assert(id.kind() == ExpressionKind::integer);
    return integers_[id.index()];
}
auto Expressions::float32(ExpressionId id) const -> float {
    assert(id.kind() == ExpressionKind::float32);
    return float32_values_[id.index()];
}
auto Expressions::float64(ExpressionId id) const -> double {
    assert(id.kind() == ExpressionKind::float64);
    return float64_values_[id.index()];
}
auto Expressions::constant(ExpressionId const id) const -> ConstantKind {
    assert(id.kind() == ExpressionKind::constant);
    return constant_kinds_[id.index()];
}
auto Expressions::operation(ExpressionId const id) const -> BinaryOperator {
    assert(id.kind() == ExpressionKind::binary);
    return binary_operators_[id.index()];
}
auto Expressions::left(ExpressionId const id) const -> ExpressionId {
    assert(id.kind() == ExpressionKind::binary);
    return binary_left_[id.index()];
}
auto Expressions::right(ExpressionId const id) const -> ExpressionId {
    assert(id.kind() == ExpressionKind::binary);
    return binary_right_[id.index()];
}
auto Expressions::span(ExpressionId const id) const -> lispb::SourceSpan {
    switch (id.kind()) {
        case ExpressionKind::reference:
            return reference_spans_[id.index()];
        case ExpressionKind::integer:
            return integer_spans_[id.index()];
        case ExpressionKind::float32:
            return float32_spans_[id.index()];
        case ExpressionKind::float64:
            return float64_spans_[id.index()];
        case ExpressionKind::constant:
            return constant_spans_[id.index()];
        case ExpressionKind::binary:
            return binary_spans_[id.index()];
    }
    std::unreachable();
}

auto Expressions::reference(OperandId const operand, lispb::SourceSpan const span) -> ExpressionId {
    auto const id{make_id(ExpressionKind::reference, reference_operands_.size())};
    reference_operands_.push_back(operand);
    reference_spans_.push_back(span);
    return id;
}
auto Expressions::literal(lispb::SignedMagnitude number, lispb::SourceSpan span) -> ExpressionId {
    auto const id{make_id(ExpressionKind::integer, integers_.size())};
    integers_.push_back(number);
    integer_spans_.push_back(span);
    return id;
}
auto Expressions::literal(float number, lispb::SourceSpan span) -> ExpressionId {
    auto const id{make_id(ExpressionKind::float32, float32_values_.size())};
    float32_values_.push_back(number);
    float32_spans_.push_back(span);
    return id;
}
auto Expressions::literal(double number, lispb::SourceSpan span) -> ExpressionId {
    auto const id{make_id(ExpressionKind::float64, float64_values_.size())};
    float64_values_.push_back(number);
    float64_spans_.push_back(span);
    return id;
}
auto Expressions::constant(ConstantKind const kind, lispb::SourceSpan const span) -> ExpressionId {
    auto const id{make_id(ExpressionKind::constant, constant_kinds_.size())};
    constant_kinds_.push_back(kind);
    constant_spans_.push_back(span);
    return id;
}
auto Expressions::binary(BinaryOperator const operation,
                         ExpressionId const left,
                         ExpressionId const right,
                         lispb::SourceSpan const span) -> ExpressionId {
    auto const id{make_id(ExpressionKind::binary, binary_operators_.size())};
    binary_operators_.push_back(operation);
    binary_left_.push_back(left);
    binary_right_.push_back(right);
    binary_spans_.push_back(span);
    return id;
}
void Expressions::clear() {
    reference_operands_.clear();
    reference_spans_.clear();
    integers_.clear();
    integer_spans_.clear();
    float32_values_.clear();
    float32_spans_.clear();
    float64_values_.clear();
    float64_spans_.clear();
    constant_kinds_.clear();
    constant_spans_.clear();
    binary_operators_.clear();
    binary_left_.clear();
    binary_right_.clear();
    binary_spans_.clear();
}
auto Expressions::make_id(ExpressionKind const kind, std::size_t const index) -> ExpressionId {
    assert(index <= 0x00ffffff);
    return {(static_cast<std::uint32_t>(kind) << 24) | static_cast<std::uint32_t>(index)};
}

}
