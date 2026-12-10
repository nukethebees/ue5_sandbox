#pragma once

#include <lispb/cpp/indices.h>
#include <lispb/cpp/syntax.h>
#include <lispb/cpp/template_id.h>
#include <lispb/indices.h>

#include <vector>

namespace lispb::codegen::ir {

struct ConstexprMembers {
    std::vector<CppTypeId> type;
    std::vector<StringId> name;
    std::vector<Syntax> initializer;
    std::vector<TemplateId> template_declaration;
};

}
