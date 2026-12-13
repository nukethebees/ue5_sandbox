#pragma once

#include <lispb/cpp/ir/range.h>
#include <lispb/indices.h>

#include <vector>

namespace lispb::cpp::ir {

struct Names {
    std::vector<StringId> spelling;
    std::vector<Range> dependencies;
};

} // namespace lispb::cpp::ir
