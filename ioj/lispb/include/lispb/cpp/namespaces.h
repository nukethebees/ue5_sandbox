#pragma once

#include <lispb/cpp/range.h>
#include <lispb/indices.h>

#include <vector>

namespace lispb::cpp::ir {

struct Namespaces {
    std::vector<StringId> name;
    std::vector<Range> children;
};

} // namespace lispb::cpp::ir
