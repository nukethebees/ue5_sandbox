#pragma once

#include <lispb/cpp/expr.h>
#include <lispb/cpp/ir/range.h>

#include <optional>
#include <vector>

namespace lispb::codegen::ir {

struct SwitchCases {
    std::vector<std::optional<Expr>> label;
    std::vector<Range> body;
    std::vector<bool> braced;
};

} // namespace lispb::codegen::ir
