#include "schema_sources.h"

#include "../src/schema_analysis.h"
#include "test_context.h"

#include <lispb/diagnostics.h>
#include <lispb/error_or.h>
#include <lispb/strings.h>
#include <lispb/syntax/evaluator.h>
#include <lispb/syntax/forms.h>
#include <lispb/syntax/source_span.h>
#include <lispb/syntax/sources.h>
#include <lispb/syntax/tokens.h>
#include <lispb/type_graph.h>

namespace lispb {
auto analyze_module_source(TestContext& ctx, SourceFileId file) -> ErrorOr<AnalyzedSchema> {
    using Result = ErrorOr<AnalyzedSchema>;
    Tokens tokens;
    Forms forms;
    Evaluator evaluator{ctx.diagnostics, ctx.sources, tokens, forms, ctx.expansions};
    auto roots{evaluator.expand_source(file)};
    RETURN_IF_ERROR(roots);
    SchemaAnalyzer analyzer{ctx.diagnostics, ctx.sources, tokens, forms, evaluator};
    RETURN_IF_ERROR(analyzer.bind_file(file, forms.items(*roots)));
    return analyzer.analyze();
}
}
