#pragma once

#include <ioj/virtual_array.h>

#include <bee/cpp/binary_operator.h>
#include <bee/cpp/expr.h>

namespace bee::cpp::ir {

struct BinaryExprs {
    ioj::VirtualArray<BinaryOperator> operation;
    ioj::VirtualArray<Expr> left;
    ioj::VirtualArray<Expr> right;
};

} // namespace bee::cpp::ir
