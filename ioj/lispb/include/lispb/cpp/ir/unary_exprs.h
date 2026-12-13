#pragma once

#include <lispb/cpp/syntax.h>
#include <lispb/cpp/unary_operator.h>

#include <vector>

namespace lispb::cpp::ir {

struct UnaryExprs {
    std::vector<UnaryOperator> operation;
    std::vector<Syntax> operand;
};

} // namespace lispb::cpp::ir
