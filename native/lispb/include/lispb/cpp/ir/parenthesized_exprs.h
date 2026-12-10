#pragma once
#include <lispb/cpp/expr.h>

#include <vector>
namespace lispb::codegen::ir {
struct ParenthesizedExprs {
    std::vector<Expr> operand;
};
}
