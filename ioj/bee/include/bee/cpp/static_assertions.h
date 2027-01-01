#pragma once

#include <ioj/virtual_array.h>

#include <bee/cpp/expr.h>

namespace bee::cpp::ir {

struct StaticAssertions {
    ioj::VirtualArray<Expr> condition;
};

} // namespace bee::cpp::ir
