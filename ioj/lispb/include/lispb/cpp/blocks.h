#pragma once

#include <ioj/index_span.h>

#include <vector>

namespace lispb::cpp::ir {

struct Blocks {
    std::vector<ioj::IndexSpan> children;
};

} // namespace lispb::cpp::ir
