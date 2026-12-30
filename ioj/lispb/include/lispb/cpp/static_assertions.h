#pragma once

#include <ioj/virtual_array.h>

#include <lispb/cpp/expr.h>

namespace lispb::cpp::ir {

struct StaticAssertions {
    ioj::VirtualArray<Expr> condition;
};

} // namespace lispb::cpp::ir
