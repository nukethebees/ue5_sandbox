#pragma once

#include "lowering.h"

#include <cstddef>
#include <vector>

namespace kernel_codegen::detail {

struct ReferenceFixture {
    // Every supported kernel scalar (i32, u32, f32 and f64) fits exactly in a double.
    std::vector<std::vector<double>> operands;
    std::vector<double> expected;
};

auto make_reference_fixture(Document const& document, ExpandedVariantId const id, std::size_t count)
    -> ReferenceFixture;

}
