#pragma once

#include <lispb/cpp/syntax.h>
#include <lispb/indices.h>

namespace lispb::cpp {

struct MemberInitializer {
    StringId member;
    Syntax value;
};

} // namespace lispb::cpp
