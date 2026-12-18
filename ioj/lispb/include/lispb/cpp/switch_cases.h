#pragma once

#include <ioj/index_span.h>

#include <lispb/cpp/expr.h>

#include <optional>
#include <vector>

namespace lispb::cpp::ir {

struct SwitchCases {
    std::vector<std::optional<Expr>> label;
    std::vector<ioj::IndexSpan> body;
    std::vector<bool> braced;
};

} // namespace lispb::cpp::ir
