#pragma once

#include <ioj/virtual_array.h>

#include <bee/cpp/include_style.h>
#include <bee/indices.h>

namespace bee::cpp::ir {

struct Includes {
    ioj::VirtualArray<StringId> path;
    ioj::VirtualArray<IncludeStyle> style;
};

} // namespace bee::cpp::ir
