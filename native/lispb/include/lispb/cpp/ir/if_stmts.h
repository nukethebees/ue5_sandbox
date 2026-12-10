#pragma once

#include <lispb/cpp/expr.h>
#include <lispb/cpp/ir/range.h>

#include <optional>
#include <vector>

namespace lispb::codegen::ir {

struct IfStmts {
    std::vector<Expr> condition;
    std::vector<Range> then_children;
    std::vector<std::optional<Range>> else_children;
    std::vector<bool> is_constexpr;
};

} // namespace lispb::codegen::ir
