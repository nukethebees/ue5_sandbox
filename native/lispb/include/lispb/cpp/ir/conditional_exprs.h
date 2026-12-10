#pragma once

#include <lispb/cpp/expr.h>

#include <vector>

namespace lispb::cpp::ir {

struct ConditionalExprs {
    std::vector<Expr> condition;
    std::vector<Expr> when_true;
    std::vector<Expr> when_false;
};

} // namespace lispb::cpp::ir
