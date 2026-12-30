#pragma once

#include <ioj/virtual_array.h>

#include <lispb/cpp/expr.h>
#include <lispb/cpp/unary_operator.h>

namespace lispb::cpp::ir {

struct UnaryExprs {
    ioj::VirtualArray<UnaryOperator> operation;
    ioj::VirtualArray<Expr> operand;
};

} // namespace lispb::cpp::ir
