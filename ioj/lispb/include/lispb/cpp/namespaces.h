#pragma once

#include <ioj/index_span.h>

#include <lispb/indices.h>

#include <vector>

namespace lispb::cpp::ir {

struct Namespaces {
    std::vector<StringId> name;
    std::vector<ioj::IndexSpan> children;
};

} // namespace lispb::cpp::ir
