#pragma once

#include <ioj/index_span.h>

#include <lispb/cpp/expr.h>

#include <vector>

namespace lispb::cpp::ir {

struct ExprStmts {
    std::vector<Expr> expr;
    std::vector<ioj::IndexSpan> dependencies;
};

} // namespace lispb::cpp::ir
