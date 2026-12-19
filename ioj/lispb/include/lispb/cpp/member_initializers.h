#pragma once

#include <lispb/cpp/syntax.h>
#include <lispb/indices.h>

#include <vector>

namespace lispb::cpp {

struct MemberInitializer {
    StringId member;
    Syntax value;
};

namespace ir {

struct MemberInitializers {
    std::vector<StringId> members;
    std::vector<Syntax> values;
};

} // namespace ir
} // namespace lispb::cpp
