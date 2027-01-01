#pragma once
#include <ioj/virtual_array.h>

#include <bee/cpp/syntax.h>

namespace bee::cpp::ir {

struct ForwardDeclarations {
    ioj::VirtualArray<Syntax> name;
};

} // namespace bee::cpp::ir
