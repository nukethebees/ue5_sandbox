#pragma once

#include <lispb/indices.h>

#include <vector>

namespace lispb::cpp::ir {

struct LineComments {
    std::vector<StringId> text;
};

} // namespace lispb::cpp::ir
