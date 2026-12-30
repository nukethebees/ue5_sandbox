#pragma once

#include <ioj/virtual_array.h>

#include <lispb/cpp/expr.h>

namespace lispb::cpp::ir {

struct ExprStmts {
    ioj::VirtualArray<Expr> expr;
};

} // namespace lispb::cpp::ir
