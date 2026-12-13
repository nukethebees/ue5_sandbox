#pragma once

#include <lispb/cpp/ir/range.h>
#include <lispb/cpp/syntax.h>

#include <vector>

namespace lispb::cpp::ir {

struct Assignments {
    std::vector<Expr> target;
    std::vector<Syntax> value;
    std::vector<Range> dependencies;
};

} // namespace lispb::cpp::ir
