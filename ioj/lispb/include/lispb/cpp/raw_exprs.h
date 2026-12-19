#pragma once

#include <lispb/indices.h>

#include <vector>

namespace lispb::cpp::ir {

struct RawExprs {
    std::vector<StringId> text;
};

} // namespace lispb::cpp::ir
