#pragma once

#include <lispb/cpp/expr.h>

#include <vector>

namespace lispb::cpp::ir {

struct StaticAssertions {
    std::vector<Expr> condition;
};

} // namespace lispb::cpp::ir
