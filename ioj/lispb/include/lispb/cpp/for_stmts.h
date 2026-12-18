#pragma once

#include <ioj/index_span.h>

#include <lispb/cpp/expr.h>
#include <lispb/cpp/node_id.h>

#include <vector>

namespace lispb::cpp::ir {

struct ForStmts {
    std::vector<NodeId> initializer;
    std::vector<Expr> condition;
    std::vector<Expr> increment;
    std::vector<ioj::IndexSpan> children;
};

} // namespace lispb::cpp::ir
