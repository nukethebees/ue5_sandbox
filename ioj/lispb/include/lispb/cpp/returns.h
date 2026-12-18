#pragma once

#include <ioj/index_span.h>

#include <lispb/cpp/syntax.h>

#include <optional>
#include <vector>

namespace lispb::cpp::ir {

struct Returns {
    std::vector<std::optional<Syntax>> expr;
    std::vector<ioj::IndexSpan> dependencies;
};

} // namespace lispb::cpp::ir
