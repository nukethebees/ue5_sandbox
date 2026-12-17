#include "schema_sources.h"

#include "../src/compiler_stages.h"
#include "../src/schema_analysis.h"
#include "test_context.h"

#include <lispb/diagnostics.h>
#include <lispb/error_or.h>
#include <lispb/project.h>
#include <lispb/schema/declarations/declarations.h>
#include <lispb/schema/declarations/schema_version.h>
#include <lispb/strings.h>
#include <lispb/syntax/evaluator.h>
#include <lispb/syntax/forms.h>
#include <lispb/syntax/reader.h>
#include <lispb/syntax/source_span.h>
#include <lispb/syntax/sources.h>
#include <lispb/syntax/tokens.h>

#include <utility>

namespace lispb {
auto analyze_module_source(TestContext& ctx, SourceFileId file) -> ErrorOr<Manifest> {
    using Result = ErrorOr<Manifest>;
    Evaluator evaluator{ctx.expansions};
    auto roots{expand_source(ctx.diagnostics, ctx.sources, ctx.tokens, ctx.forms, evaluator, file)};
    RETURN_IF_ERROR(roots);
    SchemaAnalyzer analyzer{
        ctx.diagnostics, ctx.sources, ctx.tokens, ctx.forms, evaluator, ctx.declarations};
    RETURN_IF_ERROR(analyzer.bind_file(file, ctx.forms.items(*roots)));
    Manifest manifest{manifest_schema_version, ctx.declarations, {}};
    RETURN_IF_ERROR(analyzer.analyze(manifest));
    return ok<Result>(std::move(manifest));
}

auto resolve_test_project(TestContext& ctx, Project const& project, ProjectModuleId target)
    -> ErrorOr<schema::TypeGraph> {
    Manifest manifest{manifest_schema_version, ctx.declarations, {}};
    return analyze_entry(project,
                         target,
                         ctx.sources,
                         ctx.expansions,
                         ctx.tokens,
                         ctx.forms,
                         manifest,
                         ctx.diagnostics);
}
}
