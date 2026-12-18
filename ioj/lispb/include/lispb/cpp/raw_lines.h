#pragma once

#include <ioj/index_span.h>

#include <vector>

namespace lispb::cpp::ir {

struct RawLines {
    std::vector<ioj::IndexSpan> lines;
    std::vector<ioj::IndexSpan> dependencies;
};

} // namespace lispb::cpp::ir
