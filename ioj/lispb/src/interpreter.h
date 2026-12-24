#pragma once

#include <lispb/indices.h>
#include <lispb/syntax_indices.h>

#include <span>

namespace lispb {
class Exprs;
struct ModuleLookups;
struct S7Exports;
struct SemanticAnalyzer;

class Interpreter {
  public:
    Exprs& exprs;
    SemanticAnalyzer& analysis;

    auto run(std::span<FormSpan const> root_form_spans,
             std::span<StringId const> module_names,
             ModuleLookups& module_lookups,
             S7Exports& exports) -> DiagnosticId;
};
}
