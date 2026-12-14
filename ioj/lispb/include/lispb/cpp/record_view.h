#pragma once

#include <lispb/cpp/record_definition.h>

#include <span>

namespace lispb::cpp {

struct RecordView {
    Syntax name{};
    lispb::LanguageKeyword kind{lispb::LanguageKeyword::struct_};
    std::span<NodeId const> children;
    std::span<CppTypeId const> bases;
    TemplateId template_declaration{};
    Expr requires_clause{};
    StringId export_specifier{};
    std::span<TypeDependencyId const> dependencies;
};

}
