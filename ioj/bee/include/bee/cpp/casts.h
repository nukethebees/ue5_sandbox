#pragma once

#include <ioj/virtual_array.h>

#include <bee/cpp/expr.h>
#include <bee/cpp/indices.h>

namespace bee::cpp::ir {

struct Casts {
    ioj::VirtualArray<CppTypeId> type;
    ioj::VirtualArray<Expr> operand;
};

} // namespace bee::cpp::ir
