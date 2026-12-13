#pragma once
#include <lispb/cpp/expr.h>

#include <vector>
namespace lispb::cpp::ir {
struct ParenthesizedExprs {
    std::vector<Expr> operand;
};
}
