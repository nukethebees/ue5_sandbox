#pragma once
#include <ioj/index_span.h>
#include <ioj/virtual_array.h>

#include <lispb/cpp/syntax.h>

namespace lispb::cpp::ir {

struct Records {
    ioj::VirtualArray<Syntax> name;
    ioj::VirtualArray<ioj::IndexSpan> children;
    ioj::VirtualArray<ioj::IndexSpan> bases;
    ioj::VirtualArray<ioj::IndexSpan> dependencies;
};

} // namespace lispb::cpp::ir
