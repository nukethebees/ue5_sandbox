#pragma once

#include <lispb/cpp/expr.h>
#include <lispb/cpp/ir/range.h>
#include <lispb/cpp/node_id.h>

#include <vector>

namespace lispb::cpp::ir {

struct ForStmts {
    std::vector<NodeId> initializer;
    std::vector<Expr> condition;
    std::vector<Expr> increment;
    std::vector<Range> children;
};

} // namespace lispb::cpp::ir
