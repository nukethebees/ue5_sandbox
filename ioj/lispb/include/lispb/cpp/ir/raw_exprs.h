#pragma once

#include <lispb/cpp/ir/range.h>
#include <lispb/indices.h>

#include <vector>

namespace lispb::cpp::ir {

struct RawExprs {
    std::vector<StringId> text;
    std::vector<Range> dependencies;
};

} // namespace lispb::cpp::ir
