#pragma once

#include <bee/cpp/syntax.h>
#include <bee/indices.h>

namespace bee::cpp {

struct MemberInitializer {
    StringId member;
    Syntax value;
};

} // namespace bee::cpp
