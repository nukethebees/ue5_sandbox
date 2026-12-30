#pragma once

#include <ioj/virtual_array.h>

#include <lispb/indices.h>

namespace lispb::cpp::ir {

struct LineComments {
    ioj::VirtualArray<StringId> text;
};

} // namespace lispb::cpp::ir
