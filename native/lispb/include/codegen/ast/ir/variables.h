#pragma once

#include <codegen/ast/indices.h>
#include <codegen/ast/syntax.h>
#include <codegen/ast/template_id.h>
#include <codegen/ast/variable_flags.h>
#include <lispb/indices.h>

#include <optional>
#include <vector>

namespace lispb::codegen::ir {

struct Variables {
    std::vector<CppTypeId> type;
    std::vector<Syntax> name;
    std::vector<std::optional<Syntax>> initializer;
    std::vector<TemplateId> template_declaration;
    std::vector<VariableFlags> flags;
};

} // namespace lispb::codegen::ir
