#pragma once

#include <ioj/virtual_array.h>

#include <bee/cpp/expr.h>

namespace bee::cpp::ir {

struct Subscripts {
    ioj::VirtualArray<Expr> object;
    ioj::VirtualArray<Expr> index;
};

} // namespace bee::cpp::ir
