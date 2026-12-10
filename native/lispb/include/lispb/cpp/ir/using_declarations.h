#pragma once
#include <lispb/cpp/indices.h>
#include <lispb/cpp/template_id.h>
#include <lispb/indices.h>

#include <vector>

namespace lispb::codegen::ir {

struct UsingDeclarations {
    std::vector<StringId> name;
    std::vector<CppTypeId> type;
    std::vector<TemplateId> template_declaration;
};

} // namespace lispb::codegen::ir
