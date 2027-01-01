#pragma once

#include <ioj/virtual_array.h>

#include <bee/cpp/expr.h>

namespace bee::cpp::ir {

struct ExprStmts {
    ioj::VirtualArray<Expr> expr;
};

} // namespace bee::cpp::ir
