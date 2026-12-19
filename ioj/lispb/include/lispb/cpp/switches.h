#pragma once

#include <ioj/index_span.h>

#include <lispb/cpp/expr.h>

#include <cstdint>
#include <vector>

namespace lispb::cpp {

struct SwitchCase {
    Expr label;
    ioj::IndexSpan body;
    std::uint8_t braced{1};
};

namespace ir {

using BracedX8 = std::uint8_t;

struct Switches {
    std::vector<Expr> conditions;
    std::vector<ioj::IndexSpan> case_ranges;

    std::vector<Expr> case_labels;
    std::vector<ioj::IndexSpan> case_bodies;
    std::vector<BracedX8> case_braced;
};

} // namespace ir
} // namespace lispb::cpp
