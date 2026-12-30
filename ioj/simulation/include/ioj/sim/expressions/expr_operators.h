#pragma once

#include <ioj/constrained_numbers.h>
#include <ioj/sim/expressions/expr_handle.h>
#include <ioj/sim/expressions/expression_tables.h>
#include <ioj/virtual_array.h>

#include <cstdint>
#include <limits>

namespace ioj::sim {
struct ExprOperators {
    CompositeExpressions rows;
    VirtualArray<ExprHandle> children{
        Positive<std::uint32_t>::make(std::numeric_limits<std::uint32_t>::max())};
};
}
