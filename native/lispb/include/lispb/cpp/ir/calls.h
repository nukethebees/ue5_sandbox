#pragma once

#include <lispb/cpp/ir/range.h>
#include <lispb/cpp/syntax.h>

#include <vector>

namespace lispb::codegen::ir {

struct Calls {
    std::vector<Syntax> callee;
    std::vector<Range> arguments;
};

} // namespace lispb::codegen::ir
