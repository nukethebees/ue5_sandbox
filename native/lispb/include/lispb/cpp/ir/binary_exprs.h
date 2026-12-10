#pragma once

#include <lispb/cpp/binary_operator.h>
#include <lispb/cpp/expr.h>

#include <cstdint>
#include <vector>

namespace lispb::codegen::ir {

struct BinaryExprs {
    std::vector<BinaryOperator> operation;
    std::vector<Expr> left;
    std::vector<Expr> right;
    std::vector<std::uint8_t> line_break_after;
};

} // namespace lispb::codegen::ir
