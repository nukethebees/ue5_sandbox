#pragma once

#include <ioj/index_span.h>

#include <lispb/cpp/expr.h>

#include <optional>
#include <vector>

namespace lispb::cpp::ir {

struct IfStmts {
    std::vector<Expr> condition;
    std::vector<ioj::IndexSpan> then_children;
    std::vector<std::optional<ioj::IndexSpan>> else_children;
    std::vector<bool> is_constexpr;
};

} // namespace lispb::cpp::ir
