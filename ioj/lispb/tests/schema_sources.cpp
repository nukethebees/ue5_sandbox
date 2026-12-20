#include "schema_sources.h"

#include "../src/semantic_analysis.h"
#include "test_context.h"

#include <lispb/diagnostics.h>
#include <lispb/error_or.h>
#include <lispb/evaluator.h>
#include <lispb/forms.h>
#include <lispb/indices.h>
#include <lispb/macro_evaluator.h>
#include <lispb/reader.h>
#include <lispb/sources.h>
#include <lispb/syntax_indices.h>
#include <lispb/tokens.h>

#include <span>

namespace lispb {
auto analyze_module_source(TestContext& ctx, SourceFileId file) -> ErrorOr<AnalyzedSchema> {
    using Result = ErrorOr<AnalyzedSchema>;
    Tokens tokens;
    Forms forms;
    auto root_form_span{read_forms(ctx.diagnostics, ctx.sources, tokens, forms, file)};
    RETURN_IF_ERROR(root_form_span);

    Evaluator evaluator{ctx.diagnostics, tokens, forms};
    auto definition_count{
        MacroEvaluator{ctx.diagnostics, ctx.sources, tokens, forms, ctx.expansions}.expand(
            std::span{&*root_form_span, 1}, evaluator.bindings())};
    RETURN_IF_ERROR(definition_count);
    RETURN_IF_ERROR(evaluator.evaluate_definitions(*definition_count));

    Result analyzed{};
    SemanticAnalyzer analyzer{
        ctx.diagnostics, ctx.sources, tokens, forms, evaluator, analyzed->graph, analyzed->cpp};
    RETURN_IF_ERROR(analyzer.bind_file(file, forms.ids(*root_form_span)));

    RETURN_IF_ERROR(analyzer.analyze(analyzed->exports));
    return analyzed;
}
}
