#pragma once

#include <ioj/index_span.h>
#include <ioj/virtual_array.h>

#include <lispb/cpp/expr.h>

#include <optional>

namespace lispb::cpp::ir {

struct IfStmts {
    ioj::VirtualArray<Expr> condition;
    ioj::VirtualArray<ioj::IndexSpan> then_children;
    ioj::VirtualArray<std::optional<ioj::IndexSpan>> else_children;
};

} // namespace lispb::cpp::ir
