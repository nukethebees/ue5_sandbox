#pragma once

#include <lispb/cpp/indices.h>
#include <lispb/cpp/ir/range.h>

#include <optional>
#include <vector>

namespace lispb::codegen::ir {

struct InitializerExprs {
    std::vector<std::optional<CppTypeId>> type;
    std::vector<Range> elements;
};

} // namespace lispb::codegen::ir
