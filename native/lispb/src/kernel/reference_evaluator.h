#pragma once

#include "lowering.h"

#include <lispb/kernel/module_analysis.h>

#include <cstddef>
#include <vector>

namespace lispb::kernel {

auto make_reference_fixture(Document const& document, ExpandedVariantId const id, std::size_t count)
    -> ReferenceFixture;

}
