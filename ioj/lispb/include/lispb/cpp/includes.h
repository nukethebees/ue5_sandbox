#pragma once

#include <ioj/virtual_array.h>

#include <lispb/cpp/include_style.h>
#include <lispb/indices.h>

namespace lispb::cpp::ir {

struct Includes {
    ioj::VirtualArray<StringId> path;
    ioj::VirtualArray<IncludeStyle> style;
};

} // namespace lispb::cpp::ir
