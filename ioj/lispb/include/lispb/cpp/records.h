#pragma once
#include <ioj/index_span.h>

#include <lispb/cpp/syntax.h>
#include <lispb/cpp/template_id.h>
#include <lispb/indices.h>

#include <vector>

namespace lispb::cpp::ir {

struct Records {
    std::vector<Syntax> name;
    std::vector<ioj::IndexSpan> children;
    std::vector<ioj::IndexSpan> bases;
    std::vector<TemplateId> template_declaration;
    std::vector<StringId> export_specifier;
    std::vector<ioj::IndexSpan> dependencies;
};

} // namespace lispb::cpp::ir
