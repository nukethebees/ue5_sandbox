#pragma once
#include <lispb/cpp/syntax.h>
#include <lispb/cpp/template_id.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>

#include <vector>

namespace lispb::cpp::ir {

struct ForwardDeclarations {
    std::vector<Syntax> name;
    std::vector<lispb::LanguageKeyword> kind;
    std::vector<TemplateId> template_declaration;
    std::vector<StringId> export_specifier;
};

} // namespace lispb::cpp::ir
