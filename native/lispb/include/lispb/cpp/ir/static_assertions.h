#pragma once

#include <lispb/cpp/expr.h>
#include <lispb/indices.h>

#include <vector>

namespace lispb::codegen::ir {

struct StaticAssertions {
    std::vector<Expr> condition;
    std::vector<StringId> message;
};

} // namespace lispb::codegen::ir
