#pragma once

#include <ioj/index_span.h>
#include <ioj/virtual_array.h>

#include <lispb/indices.h>

namespace lispb::cpp::ir {

struct Names {
    ioj::VirtualArray<StringId> spelling;
    ioj::VirtualArray<ioj::IndexSpan> dependencies;
};

} // namespace lispb::cpp::ir
