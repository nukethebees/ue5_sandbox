#pragma once

#include <lispb/cpp/syntax.h>

#include <optional>
#include <vector>

namespace lispb::cpp::ir {

struct Returns {
    std::vector<std::optional<Syntax>> expr;
};

} // namespace lispb::cpp::ir
