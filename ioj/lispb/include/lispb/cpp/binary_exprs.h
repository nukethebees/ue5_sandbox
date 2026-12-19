#pragma once

#include <lispb/cpp/binary_operator.h>
#include <lispb/cpp/expr.h>

#include <vector>

namespace lispb::cpp::ir {

struct BinaryExprs {
    std::vector<BinaryOperator> operation;
    std::vector<Expr> left;
    std::vector<Expr> right;
};

} // namespace lispb::cpp::ir
