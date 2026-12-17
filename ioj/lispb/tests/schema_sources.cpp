#include "schema_sources.h"

#include "../src/compiler_stages.h"
#include "../src/schema_analysis.h"
#include "test_context.h"

#include <lispb/diagnostics.h>
#include <lispb/error_or.h>
#include <lispb/project.h>
#include <lispb/schema/declarations/declarations.h>
#include <lispb/schema/declarations/manifest.h>
#include <lispb/schema/declarations/schema_version.h>
#include <lispb/schema/type_graph.h>
#include <lispb/strings.h>
#include <lispb/syntax/evaluator.h>
#include <lispb/syntax/forms.h>
#include <lispb/syntax/source_span.h>
#include <lispb/syntax/sources.h>
#include <lispb/syntax/tokens.h>

#include <utility>

namespace lispb {
auto analyze_module_source(TestContext& ctx, SourceFileId file) -> ErrorOr<Manifest> {
    using Result = ErrorOr<Manifest>;
    Evaluator evaluator{ctx.diagnostics, ctx.sources, ctx.tokens, ctx.forms, ctx.expansions};
    auto roots{evaluator.expand_source(file)};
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
    using Result = ErrorOr<schema::TypeGraph>;

    EntryLoader loader{project, ctx.sources, ctx.diagnostics};
    auto files{loader.load_files(target)};
    RETURN_IF_ERROR(files);

    EntryScanner scanner{ctx.sources, ctx.tokens, ctx.diagnostics};
    RETURN_IF_ERROR(scanner.scan(*files));

    EntryParser parser{ctx.strings, ctx.tokens, ctx.forms, ctx.diagnostics};
    RETURN_IF_ERROR(parser.parse(*files));

    Evaluator evaluator{ctx.diagnostics, ctx.sources, ctx.tokens, ctx.forms, ctx.expansions};
    SchemaAnalyzer analysis{
        ctx.diagnostics, ctx.sources, ctx.tokens, ctx.forms, evaluator, ctx.declarations};
    EntryEvaluator entry{project, ctx.sources, ctx.tokens, ctx.forms, evaluator, ctx.diagnostics};
    RETURN_IF_ERROR(entry.evaluate(*files, analysis));

    Manifest manifest{manifest_schema_version, ctx.declarations, {}};
    RETURN_IF_ERROR(analysis.analyze(manifest));

    return schema::resolve_type_graph(ctx.diagnostics, manifest);
}
}
