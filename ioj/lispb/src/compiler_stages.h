#pragma once
#include "schema_analysis.h"

#include <lispb/error_or.h>
#include <lispb/project_module_id.h>
#include <lispb/schema/type_graph.h>
#include <lispb/syntax/evaluator.h>
#include <lispb/syntax/handle_range.h>
#include <lispb/syntax/token_range.h>

#include <span>
#include <vector>
namespace lispb {
class Project;
struct Manifest;
struct CompilationFile {
    ProjectModuleId module;
    SourceFileId source;
    TokenRange tokens;
    HandleRange roots;
};
auto load_files(Project const& project,
                ProjectModuleId target,
                Sources& sources,
                Diagnostics& diagnostics) -> ErrorOr<std::vector<CompilationFile>>;
auto scan(Sources& sources,
          Tokens& tokens,
          std::span<CompilationFile> files,
          Diagnostics& diagnostics) -> DiagnosticId;
auto parse(Sources& sources,
           Tokens& tokens,
           Forms& forms,
           std::span<CompilationFile> files,
           Diagnostics& diagnostics) -> DiagnosticId;
struct EntryEvaluator {
    Project const& project;
    Sources& sources;
    Tokens& tokens;
    Forms& forms;
    Evaluator& evaluator;
    Diagnostics& diagnostics;
    auto evaluate(std::span<CompilationFile const> files, Manifest& manifest) -> DiagnosticId;
};
auto analyze_entry(Project const& project,
                   ProjectModuleId target,
                   Sources& sources,
                   MacroExpansions& expansions,
                   Tokens& tokens,
                   Forms& forms,
                   Manifest& manifest,
                   Diagnostics& diagnostics) -> ErrorOr<schema::TypeGraph>;
auto resolve_types(Manifest const& manifest, Diagnostics& diagnostics)
    -> ErrorOr<schema::TypeGraph>;
}
