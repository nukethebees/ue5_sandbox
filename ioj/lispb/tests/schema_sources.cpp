#include "schema_sources.h"

#include "../src/schema_analysis.h"
#include "test_context.h"

#include <lispb/diagnostics.h>
#include <lispb/error_or.h>
#include <lispb/evaluator.h>
#include <lispb/forms.h>
#include <lispb/indices.h>
#include <lispb/sources.h>
#include <lispb/syntax_indices.h>
#include <lispb/tokens.h>

namespace lispb {
auto analyze_module_source(TestContext& ctx, SourceFileId file) -> ErrorOr<AnalyzedSchema> {
    using Result = ErrorOr<AnalyzedSchema>;
    Tokens tokens;
    Forms forms;
    Evaluator evaluator{ctx.diagnostics, ctx.sources, tokens, forms, ctx.expansions};
    auto roots{evaluator.expand_source(file)};
    RETURN_IF_ERROR(roots);

    Result analyzed{};
    SchemaAnalyzer analyzer{ctx.diagnostics,
                            ctx.sources,
                            tokens,
                            forms,
                            evaluator,
                            analyzed->graph,
                            analyzed->semantic,
                            analyzed->cpp};
    RETURN_IF_ERROR(analyzer.bind_file(file, forms.items(*roots)));

    StringId constructors_path{};
    RETURN_IF_ERROR(analyzer.analyze(constructors_path));
    return analyzed;
}
}
