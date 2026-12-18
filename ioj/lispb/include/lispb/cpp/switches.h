#pragma once

#include <ioj/index_span.h>

#include <lispb/cpp/expr.h>

#include <vector>

namespace lispb::cpp::ir {

struct Switches {
    std::vector<Expr> condition;
    std::vector<ioj::IndexSpan> cases;
};

} // namespace lispb::cpp::ir
