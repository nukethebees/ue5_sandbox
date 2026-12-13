#pragma once

#include <lispb/cpp/ir/range.h>

#include <vector>

namespace lispb::cpp::ir {

struct RawLines {
    std::vector<Range> lines;
    std::vector<Range> dependencies;
};

} // namespace lispb::cpp::ir
