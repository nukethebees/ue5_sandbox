#pragma once

#include <ioj/virtual_array.h>

#include <lispb/cpp/expr.h>

namespace lispb::cpp::ir {

struct Subscripts {
    ioj::VirtualArray<Expr> object;
    ioj::VirtualArray<Expr> index;
};

} // namespace lispb::cpp::ir
