#pragma once

#include <lispb/cpp/syntax.h>
#include <lispb/indices.h>

#include <optional>
#include <vector>

namespace lispb::cpp::ir {

struct Enumerators {
    std::vector<StringId> name;
    std::vector<std::optional<Syntax>> initializer;
};

} // namespace lispb::cpp::ir
