#pragma once

#include <ioj/virtual_array.h>

#include <bee/indices.h>

namespace bee::cpp::ir {

struct RawNodes {
    ioj::VirtualArray<StringId> text;
};

} // namespace bee::cpp::ir
