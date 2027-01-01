#pragma once
#include <ioj/index_span.h>
#include <ioj/virtual_array.h>

#include <bee/cpp/syntax.h>

namespace bee::cpp::ir {

struct Records {
    ioj::VirtualArray<Syntax> name;
    ioj::VirtualArray<ioj::IndexSpan> children;
    ioj::VirtualArray<ioj::IndexSpan> bases;
    ioj::VirtualArray<ioj::IndexSpan> dependencies;
};

} // namespace bee::cpp::ir
