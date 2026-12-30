#pragma once

#include <ioj/index_span.h>
#include <ioj/virtual_array.h>

#include <lispb/indices.h>

namespace lispb::cpp::ir {

struct Namespaces {
    ioj::VirtualArray<StringId> name;
    ioj::VirtualArray<ioj::IndexSpan> children;
};

} // namespace lispb::cpp::ir
