#pragma once
#include <ioj/virtual_array.h>

#include <lispb/cpp/syntax.h>

namespace lispb::cpp::ir {

struct ForwardDeclarations {
    ioj::VirtualArray<Syntax> name;
};

} // namespace lispb::cpp::ir
