#pragma once

#include <ioj/index_span.h>

#include <vector>

namespace lispb::cpp::ir {

struct LambdaExprs {
    std::vector<ioj::IndexSpan> parameters;
    std::vector<ioj::IndexSpan> body;
};

} // namespace lispb::cpp::ir
