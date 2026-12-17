#pragma once

#include <lispb/error_or.h>
#include <lispb/indices.h>
#include <lispb/project_module_id.h>
#include <lispb/syntax/handle_range.h>
#include <lispb/syntax/indices.h>
#include <lispb/syntax/token_range.h>

#include <span>
#include <vector>

namespace lispb {
class Evaluator;
class Project;
struct SchemaAnalyzer;

struct CompilationFile {
    ProjectModuleId module;
    SourceFileId source;
    TokenRange tokens;
    HandleRange roots;
};

struct EntryLoader {
    Project const& project;
    Sources& sources;
    Diagnostics& diagnostics;

    auto load_files(ProjectModuleId target) -> ErrorOr<std::vector<CompilationFile>>;
};

struct EntryScanner {
    Sources const& sources;
    Tokens& tokens;
    Diagnostics& diagnostics;

    auto scan(std::span<CompilationFile> files) -> DiagnosticId;
};

struct EntryParser {
    Strings& strings;
    Tokens& tokens;
    Forms& forms;
    Diagnostics& diagnostics;

    auto parse(std::span<CompilationFile> files) -> DiagnosticId;
};

struct EntryEvaluator {
    Project const& project;
    Sources const& sources;
    Tokens const& tokens;
    Forms& forms;
    Evaluator& evaluator;
    Diagnostics& diagnostics;

    auto evaluate(std::span<CompilationFile const> files, SchemaAnalyzer& analysis) -> DiagnosticId;
};
}
