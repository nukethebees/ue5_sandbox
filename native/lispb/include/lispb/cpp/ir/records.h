#pragma once
#include <lispb/cpp/ir/range.h>
#include <lispb/cpp/record_kind.h>
#include <lispb/cpp/syntax.h>
#include <lispb/cpp/template_id.h>
#include <lispb/indices.h>

#include <vector>

namespace lispb::codegen::ir {

struct Records {
    std::vector<Syntax> name;
    std::vector<Range> children;
    std::vector<Range> bases;
    std::vector<TemplateId> template_declaration;
    std::vector<Expr> requires_clause;
    std::vector<StringId> export_specifier;
    std::vector<RecordKind> record_kind;
    std::vector<Range> dependencies;
};

} // namespace lispb::codegen::ir
