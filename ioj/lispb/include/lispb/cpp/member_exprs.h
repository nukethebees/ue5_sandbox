#pragma once

#include <ioj/virtual_array.h>

#include <lispb/cpp/expr.h>
#include <lispb/indices.h>

namespace lispb::cpp::ir {

struct MemberExprs {
    ioj::VirtualArray<Expr> object;
    ioj::VirtualArray<StringId> member;
};

} // namespace lispb::cpp::ir
