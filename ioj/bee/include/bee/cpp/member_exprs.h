#pragma once

#include <ioj/virtual_array.h>

#include <bee/cpp/expr.h>
#include <bee/indices.h>

namespace bee::cpp::ir {

struct MemberExprs {
    ioj::VirtualArray<Expr> object;
    ioj::VirtualArray<StringId> member;
};

} // namespace bee::cpp::ir
