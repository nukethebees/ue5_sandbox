#pragma once

#include <ioj/index_span.h>

#include <lispb/cpp/indices.h>

#include <optional>
#include <vector>

namespace lispb::cpp::ir {

struct InitializerExprs {
    std::vector<std::optional<CppTypeId>> type;
    std::vector<ioj::IndexSpan> elements;
};

} // namespace lispb::cpp::ir
