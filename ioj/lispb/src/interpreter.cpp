#include "interpreter.h"

#include "semantic_analysis.h"

#include <lispb/error_or.h>
#include <lispb/evaluator.h>
#include <lispb/forms.h>
#include <lispb/indices.h>
#include <lispb/module_lookups.h>
#include <lispb/syntax_indices.h>

#include <cstdint>
#include <span>

namespace lispb {
auto Interpreter::run(Diagnostics& diagnostics,
                      Sources const& sources,
                      Tokens const& tokens,
                      Forms const& forms,
                      std::span<FormSpan const> root_form_spans,
                      std::span<StringId const> module_names,
                      ModuleLookups& module_lookups) -> DiagnosticId {
    using Result = DiagnosticId;

    exprs.add_macros(module_lookups);

    Evaluator evaluator{diagnostics, tokens, forms, module_lookups};
    SemanticAnalyzer analysis{
        diagnostics, sources, tokens, forms, module_lookups, evaluator, graph, requests};

    RETURN_IF_ERROR(analysis.bind_definitions(root_form_spans, module_lookups));
    RETURN_IF_ERROR(evaluator.evaluate_definitions());

    for (std::uint32_t module_index{}; module_index < root_form_spans.size(); ++module_index) {
        RETURN_IF_ERROR(analysis.bind_module(
            ModuleId{module_index}, forms.ids(root_form_spans[module_index]), module_lookups));
    }

    RETURN_IF_ERROR(module_lookups.check_imports(diagnostics, tokens, module_names));

    return analysis.analyze(root_form_spans, exports, exprs);
}
}
