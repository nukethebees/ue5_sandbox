#pragma once

#include <ioj/index_span.h>
#include <ioj/virtual_array.h>

#include <bee/indices.h>

namespace bee::cpp::ir {

struct Names {
    ioj::VirtualArray<StringId> spelling;
    ioj::VirtualArray<ioj::IndexSpan> dependencies;
};

} // namespace bee::cpp::ir
