#pragma once

#include <ioj/index_span.h>
#include <ioj/virtual_array.h>

namespace lispb::cpp::ir {

struct RawLines {
    ioj::VirtualArray<ioj::IndexSpan> lines;
};

} // namespace lispb::cpp::ir
