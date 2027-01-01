#pragma once

#include <ioj/index_span.h>
#include <ioj/virtual_array.h>

#include <bee/cpp/expr.h>

#include <optional>

namespace bee::cpp::ir {

struct IfStmts {
    ioj::VirtualArray<Expr> condition;
    ioj::VirtualArray<ioj::IndexSpan> then_children;
    ioj::VirtualArray<std::optional<ioj::IndexSpan>> else_children;
};

} // namespace bee::cpp::ir
