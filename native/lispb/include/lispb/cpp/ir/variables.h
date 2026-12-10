#pragma once

#include <lispb/cpp/indices.h>
#include <lispb/cpp/syntax.h>
#include <lispb/cpp/template_id.h>
#include <lispb/cpp/variable_flags.h>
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
