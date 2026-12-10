#pragma once
#include <kernel_codegen/indices.h>

#include <vector>

namespace kernel_codegen::detail {
struct ReferenceFixture {
    // Every supported kernel scalar (i32, u32, f32 and f64) fits exactly in a double.
    std::vector<std::vector<double>> operands;
    std::vector<double> expected;
};

struct ModuleAnalysis {
    ModuleId module;
    EmissionId emission;
    std::vector<ReferenceFixture> fixtures;
};

}
