#pragma once

#include <ioj/index_span.h>

#include <lispb/cpp/syntax.h>

#include <vector>

namespace lispb::cpp::ir {

struct Assignments {
    std::vector<Expr> target;
    std::vector<Syntax> value;
    std::vector<ioj::IndexSpan> dependencies;
};

} // namespace lispb::cpp::ir
