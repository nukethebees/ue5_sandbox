#pragma once
#include <lispb/cpp/syntax.h>

#include <vector>

namespace lispb::cpp::ir {

struct ForwardDeclarations {
    std::vector<Syntax> name;
};

} // namespace lispb::cpp::ir
