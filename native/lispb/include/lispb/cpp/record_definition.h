#pragma once

#include <lispb/cpp/indices.h>
#include <lispb/cpp/node_id.h>
#include <lispb/cpp/record_kind.h>
#include <lispb/cpp/syntax.h>
#include <lispb/cpp/template_id.h>
#include <lispb/indices.h>

#include <vector>

namespace lispb::codegen {

struct RecordDefinition {
    Syntax name{};
    RecordKind kind{RecordKind::struct_};
    std::vector<NodeId> children;
    std::vector<CppTypeId> bases;
    TemplateId template_declaration{};
    Expr requires_clause{};
    StringId export_specifier{};
    std::vector<TypeDependencyId> dependencies;
};

}
