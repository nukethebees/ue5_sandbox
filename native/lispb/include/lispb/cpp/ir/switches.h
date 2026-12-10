#pragma once

#include <lispb/cpp/expr.h>
#include <lispb/cpp/ir/range.h>

#include <vector>

namespace lispb::cpp::ir {

struct Switches {
    std::vector<Expr> condition;
    std::vector<Range> cases;
};

} // namespace lispb::cpp::ir
