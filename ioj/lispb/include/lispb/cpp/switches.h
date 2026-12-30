#pragma once

#include <ioj/index_span.h>
#include <ioj/virtual_array.h>

#include <lispb/cpp/expr.h>

#include <cstdint>

namespace lispb::cpp {

struct SwitchCase {
    Expr label;
    ioj::IndexSpan body;
    std::uint8_t braced{1};
};

namespace ir {

using BracedX8 = std::uint8_t;

struct Switches {
    ioj::VirtualArray<Expr> conditions;
    ioj::VirtualArray<ioj::IndexSpan> case_ranges;

    ioj::VirtualArray<Expr> case_labels;
    ioj::VirtualArray<ioj::IndexSpan> case_bodies;
    ioj::VirtualArray<BracedX8> case_braced;
};

} // namespace ir
} // namespace lispb::cpp
