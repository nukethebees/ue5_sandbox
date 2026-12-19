#pragma once

#include <lispb/cpp/expr.h>
#include <lispb/cpp/unary_operator.h>

#include <vector>

namespace lispb::cpp::ir {

struct UnaryExprs {
    std::vector<UnaryOperator> operation;
    std::vector<Expr> operand;
};

} // namespace lispb::cpp::ir
