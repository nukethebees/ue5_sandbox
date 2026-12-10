#pragma once

#include <lispb/cpp/expr.h>
#include <lispb/cpp/ir/range.h>

#include <optional>
#include <vector>

namespace lispb::cpp::ir {

struct SwitchCases {
    std::vector<std::optional<Expr>> label;
    std::vector<Range> body;
    std::vector<bool> braced;
};

} // namespace lispb::cpp::ir
