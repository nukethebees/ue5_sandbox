#pragma once

#include <lispb/cpp/ir/range.h>
#include <lispb/cpp/syntax.h>

#include <vector>

namespace lispb::cpp::ir {

struct Calls {
    std::vector<Syntax> callee;
    std::vector<Range> arguments;
};

} // namespace lispb::cpp::ir
