#pragma once
#include <ioj/virtual_array.h>

#include <bee/cpp/expr.h>
namespace bee::cpp::ir {
struct ParenthesizedExprs {
    ioj::VirtualArray<Expr> operand;
};
}
