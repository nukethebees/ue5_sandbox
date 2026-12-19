#pragma once

#include <lispb/cpp/syntax.h>

#include <vector>

namespace lispb::cpp::ir {

struct Assignments {
    std::vector<Expr> target;
    std::vector<Syntax> value;
};

} // namespace lispb::cpp::ir
