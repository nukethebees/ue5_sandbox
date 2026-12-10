#pragma once

#include <lispb/cpp/expr.h>
#include <lispb/cpp/ir/range.h>

#include <vector>

namespace lispb::codegen::ir {

struct ExprStmts {
    std::vector<Expr> expr;
    std::vector<Range> dependencies;
};

} // namespace lispb::codegen::ir
