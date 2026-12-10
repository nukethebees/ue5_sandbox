#pragma once

#include <lispb/cpp/expr.h>
#include <lispb/cpp/ir/range.h>

#include <vector>

namespace lispb::cpp::ir {

struct ExprStmts {
    std::vector<Expr> expr;
    std::vector<Range> dependencies;
};

} // namespace lispb::cpp::ir
