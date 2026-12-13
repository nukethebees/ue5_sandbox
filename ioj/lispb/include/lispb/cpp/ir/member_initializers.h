#pragma once

#include <lispb/cpp/syntax.h>
#include <lispb/indices.h>

#include <vector>

namespace lispb::cpp::ir {

struct MemberInitializers {
    std::vector<StringId> member;
    std::vector<Syntax> value;
};

} // namespace lispb::cpp::ir
