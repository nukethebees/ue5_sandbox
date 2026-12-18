#pragma once

#include <lispb/cpp/expr.h>
#include <lispb/indices.h>

#include <cstdint>
#include <vector>

namespace lispb::cpp::ir {

struct MemberExprs {
    std::vector<Expr> object;
    std::vector<StringId> member;
    std::vector<std::uint8_t> through_pointer;
};

} // namespace lispb::cpp::ir
