#pragma once

#include <ioj/index_span.h>
#include <ioj/virtual_array.h>

namespace bee::cpp::ir {

struct RawLines {
    ioj::VirtualArray<ioj::IndexSpan> lines;
};

} // namespace bee::cpp::ir
