#pragma once

#include <bee/cpp/syntax.h>
#include <bee/indices.h>

namespace bee::cpp {

struct EnumeratorDefinition {
    StringId name{};
    Syntax initializer{};
};

} // namespace bee::cpp
