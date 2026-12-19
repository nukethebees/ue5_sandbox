#pragma once

#include <lispb/cpp/expr.h>

#include <vector>

namespace lispb::cpp::ir {

struct ExprStmts {
    std::vector<Expr> expr;
};

} // namespace lispb::cpp::ir
