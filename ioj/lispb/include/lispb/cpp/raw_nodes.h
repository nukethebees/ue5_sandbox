#pragma once

#include <ioj/index_span.h>

#include <lispb/indices.h>

#include <vector>

namespace lispb::cpp::ir {

struct RawNodes {
    std::vector<StringId> text;
    std::vector<ioj::IndexSpan> parts;
    std::vector<ioj::IndexSpan> dependencies;
};

} // namespace lispb::cpp::ir
