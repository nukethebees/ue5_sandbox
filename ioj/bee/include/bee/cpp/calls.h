#pragma once

#include <ioj/index_span.h>
#include <ioj/virtual_array.h>

#include <bee/cpp/syntax.h>

namespace bee::cpp::ir {

struct Calls {
    ioj::VirtualArray<Syntax> callee;
    ioj::VirtualArray<ioj::IndexSpan> arguments;
};

} // namespace bee::cpp::ir
