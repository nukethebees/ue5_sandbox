#pragma once

#include <lispb/cpp/indices.h>
#include <lispb/cpp/node_id.h>
#include <lispb/cpp/syntax.h>
#include <lispb/cpp/template_id.h>
#include <lispb/indices.h>

#include <vector>

namespace lispb::cpp {

struct RecordDefinition {
    Syntax name{};
    std::vector<NodeId> children;
    std::vector<CppTypeId> bases;
    TemplateId template_declaration{};
    StringId export_specifier{};
    std::vector<TypeDependencyId> dependencies;
};

}
