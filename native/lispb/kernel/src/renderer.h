#pragma once

#include "validation.h"

#include <codegen/ast/indices.h>
#include <kernel_codegen/document.h>
#include <kernel_codegen/indices.h>
#include <lispb/compilation.h>

#include <vector>

namespace lispb::codegen {
class CppIR;
}

namespace kernel_codegen::detail {

// Consume analysis for this document; no source validation occurs during lowering.
auto lower_files(lispb::codegen::CppIR& cpp,
                 Document const& document,
                 ModuleAnalysis const& analysis) -> std::vector<lispb::codegen::CppFileId>;

}
