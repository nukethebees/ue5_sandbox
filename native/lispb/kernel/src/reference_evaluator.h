#pragma once

#include "lowering.h"

#include <kernel_codegen/module_analysis.h>

#include <cstddef>
#include <vector>

namespace kernel_codegen::detail {

auto make_reference_fixture(Document const& document, ExpandedVariantId const id, std::size_t count)
    -> ReferenceFixture;

}
