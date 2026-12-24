#pragma once

#include "cpp_requests.h"
#include "s7_export.h"

#include <lispb/exprs.h>
#include <lispb/indices.h>
#include <lispb/syntax_indices.h>
#include <lispb/type_graph.h>

#include <span>

namespace lispb {
struct ModuleLookups;

class Interpreter {
  public:
    Exprs exprs{};
    TypeGraph graph;
    cpp::Requests requests;
    S7Exports exports;

    auto run(Diagnostics& diagnostics,
             Sources const& sources,
             Tokens const& tokens,
             Forms const& forms,
             std::span<FormSpan const> root_form_spans,
             std::span<StringId const> module_names,
             ModuleLookups& module_lookups) -> DiagnosticId;
};
}
