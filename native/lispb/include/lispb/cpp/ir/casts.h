#pragma once

#include <lispb/cpp/expr.h>
#include <lispb/cpp/indices.h>

#include <vector>

namespace lispb::codegen::ir {

struct Casts {
    std::vector<CppTypeId> type;
    std::vector<Expr> operand;
};

} // namespace lispb::codegen::ir
