#pragma once

#include <ioj/virtual_array.h>

#include <bee/cpp/expr.h>
#include <bee/cpp/unary_operator.h>

namespace bee::cpp::ir {

struct UnaryExprs {
    ioj::VirtualArray<UnaryOperator> operation;
    ioj::VirtualArray<Expr> operand;
};

} // namespace bee::cpp::ir
