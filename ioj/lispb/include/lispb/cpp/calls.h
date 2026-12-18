#pragma once

#include <ioj/index_span.h>

#include <lispb/cpp/syntax.h>

#include <vector>

namespace lispb::cpp::ir {

struct Calls {
    std::vector<Syntax> callee;
    std::vector<ioj::IndexSpan> arguments;
};

} // namespace lispb::cpp::ir
