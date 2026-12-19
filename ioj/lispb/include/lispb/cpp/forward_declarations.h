#pragma once
#include <lispb/cpp/syntax.h>
#include <lispb/cpp/template_id.h>

#include <vector>

namespace lispb::cpp::ir {

struct ForwardDeclarations {
    std::vector<Syntax> name;
    std::vector<TemplateId> template_declaration;
};

} // namespace lispb::cpp::ir
