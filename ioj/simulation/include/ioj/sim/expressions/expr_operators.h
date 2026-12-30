#pragma once

#include <ioj/expr_kind.h>
#include <ioj/index_span.h>
#include <ioj/sim/expressions/expr_handle.h>
#include <ioj/sim/expressions/expr_result.h>

#include <memory_resource>
#include <vector>

namespace ioj::sim {
struct ExprOperators {
    explicit ExprOperators(
        std::pmr::memory_resource& memory = *std::pmr::get_default_resource()) noexcept
        : results{&memory}
        , kinds{&memory}
        , child_ranges{&memory}
        , children{&memory} {}

    std::pmr::vector<ExprResult> results;
    std::pmr::vector<ExprKind> kinds;
    std::pmr::vector<IndexSpan> child_ranges;
    std::pmr::vector<ExprHandle> children;
};
}
