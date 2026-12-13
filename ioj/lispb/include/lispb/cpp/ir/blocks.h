#pragma once

#include <lispb/cpp/ir/range.h>

#include <vector>

namespace lispb::cpp::ir {

struct Blocks {
    std::vector<Range> children;
};

} // namespace lispb::cpp::ir
