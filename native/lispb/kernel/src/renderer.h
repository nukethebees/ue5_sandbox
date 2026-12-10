#pragma once

#include "validation.h"

#include <lispb/compilation.h>
#include <lispb/cpp/indices.h>
#include <lispb/kernel/document.h>
#include <lispb/kernel/indices.h>

#include <vector>

namespace lispb::cpp {
class CppIR;
}

namespace lispb::kernel {

// Consume analysis for this document; no source validation occurs during lowering.
auto lower_files(lispb::cpp::CppIR& cpp, Document const& document, ModuleAnalysis const& analysis)
    -> std::vector<lispb::cpp::CppFileId>;

}
