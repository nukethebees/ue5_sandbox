#pragma once

#include <ioj/virtual_array.h>

#include <lispb/cpp/expr.h>
#include <lispb/cpp/indices.h>

namespace lispb::cpp::ir {

struct Casts {
    ioj::VirtualArray<CppTypeId> type;
    ioj::VirtualArray<Expr> operand;
};

} // namespace lispb::cpp::ir
