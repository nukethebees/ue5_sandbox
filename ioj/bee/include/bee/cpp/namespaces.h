#pragma once

#include <ioj/index_span.h>
#include <ioj/virtual_array.h>

#include <bee/indices.h>

namespace bee::cpp::ir {

struct Namespaces {
    ioj::VirtualArray<StringId> name;
    ioj::VirtualArray<ioj::IndexSpan> children;
};

} // namespace bee::cpp::ir
