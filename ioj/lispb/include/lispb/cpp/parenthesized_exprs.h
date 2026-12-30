#pragma once
#include <ioj/virtual_array.h>

#include <lispb/cpp/expr.h>
namespace lispb::cpp::ir {
struct ParenthesizedExprs {
    ioj::VirtualArray<Expr> operand;
};
}
