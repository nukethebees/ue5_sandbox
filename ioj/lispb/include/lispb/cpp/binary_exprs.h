#pragma once

#include <ioj/virtual_array.h>

#include <lispb/cpp/binary_operator.h>
#include <lispb/cpp/expr.h>

namespace lispb::cpp::ir {

struct BinaryExprs {
    ioj::VirtualArray<BinaryOperator> operation;
    ioj::VirtualArray<Expr> left;
    ioj::VirtualArray<Expr> right;
};

} // namespace lispb::cpp::ir
