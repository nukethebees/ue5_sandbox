#pragma once

#include <lispb/cpp/ir/range.h>
#include <lispb/cpp/syntax.h>

#include <optional>
#include <vector>

namespace lispb::cpp::ir {

struct Returns {
    std::vector<std::optional<Syntax>> expr;
    std::vector<Range> dependencies;
};

} // namespace lispb::cpp::ir
