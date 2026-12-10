#pragma once

#include <lispb/kernel/document.h>
#include <lispb/kernel/indices.h>
#include <lispb/kernel/module_analysis.h>

#include <vector>

namespace lispb {
class Syntax;
}

namespace lispb::kernel {
// Validate the module and prepare any requested reference fixtures before lowering.
auto analyze(lispb::Syntax& syntax, Document const& document, ModuleId module) -> ModuleAnalysis;
}
