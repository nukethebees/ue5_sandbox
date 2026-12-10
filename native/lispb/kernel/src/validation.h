#pragma once

#include <kernel_codegen/document.h>
#include <kernel_codegen/indices.h>
#include <kernel_codegen/module_analysis.h>

#include <vector>

namespace lispb::codegen::sexpr {
class Syntax;
}

namespace kernel_codegen::detail {
// Validate the module and prepare any requested reference fixtures before lowering.
auto analyze(lispb::codegen::sexpr::Syntax& syntax, Document const& document, ModuleId module)
    -> ModuleAnalysis;
}
