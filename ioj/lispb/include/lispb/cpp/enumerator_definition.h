#pragma once

#include <lispb/cpp/syntax.h>
#include <lispb/indices.h>

namespace lispb::cpp {

struct EnumeratorDefinition {
    StringId name{};
    Syntax initializer{};
};

} // namespace lispb::cpp
