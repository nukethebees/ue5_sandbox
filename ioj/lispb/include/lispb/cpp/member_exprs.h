#pragma once

#include <lispb/cpp/expr.h>
#include <lispb/indices.h>

#include <vector>

namespace lispb::cpp::ir {

struct MemberExprs {
    std::vector<Expr> object;
    std::vector<StringId> member;
};

} // namespace lispb::cpp::ir
