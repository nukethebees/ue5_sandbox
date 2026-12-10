#include "renderer.h"

#include "lowering.h"
#include "test_renderer.h"

#include <codegen/ast/cpp_files.h>
#include <codegen/ast/cpp_ir.h>
#include <codegen/ast/cpp_renderer.h>
#include <codegen/ast/indices.h>
#include <codegen/ast/modules.h>
#include <kernel_codegen/document.h>
#include <lispb/strings.h>

#include <filesystem>
#include <vector>

namespace kernel_codegen::detail {
auto lower_files(lispb::codegen::CppIR& cpp,
                 Document const& document,
                 ModuleAnalysis const& analysis) -> std::vector<lispb::codegen::CppFileId> {
    auto const emission{analysis.emission};
    auto const generated{lower_module(cpp, analysis.module, emission, document)};
    auto const generated_index{cpp.modules.index(generated)};
    std::vector<lispb::codegen::CppFileId> files{cpp.modules.header[generated_index],
                                                 cpp.modules.source[generated_index]};
    if (document.emissions.tests(emission)) {
        files.push_back(
            lower_standard_tests(cpp, emission, analysis.module, document, analysis.fixtures));
    }

    return files;
}
}
