#pragma once
#include <lispb/compiled_target.h>
#include <lispb/diagnostics.h>
#include <lispb/error_or.h>
#include <lispb/indices.h>
#include <lispb/project_module_id.h>
#include <lispb/strings.h>
#include <lispb/syntax/indices.h>
#include <lispb/syntax/macro_expansions.h>
#include <lispb/syntax/sources.h>

#include <span>
#include <vector>

namespace lispb {
class Evaluator;
struct AnalyzedSchema;
class Project;
struct SchemaAnalyzer;

class Compiler {
  public:
    Compiler() = default;
    Compiler(Compiler const&) = delete;
    Compiler(Compiler&&) = delete;
    auto operator=(Compiler const&) -> Compiler& = delete;
    auto operator=(Compiler&&) -> Compiler& = delete;

    auto diagnostics() -> Diagnostics& { return diagnostics_; }
    auto diagnostics() const -> Diagnostics const& { return diagnostics_; }
    auto sources() -> Sources& { return sources_; }
    auto sources() const -> Sources const& { return sources_; }
    auto expansions() -> MacroExpansions& { return expansions_; }
    auto expansions() const -> MacroExpansions const& { return expansions_; }
    auto compile(Project const& project, ProjectModuleId target) -> ErrorOr<CompiledTarget>;

  private:
    struct CompilationFile;

    auto analyze(Project const& project, ProjectModuleId target) -> ErrorOr<AnalyzedSchema>;
    auto load_files(Project const& project, ProjectModuleId target)
        -> ErrorOr<std::vector<CompilationFile>>;
    auto scan(std::span<CompilationFile> files, Tokens& tokens) -> DiagnosticId;
    auto parse(std::span<CompilationFile> files, Tokens& tokens, Forms& forms) -> DiagnosticId;
    auto evaluate(Project const& project,
                  std::span<CompilationFile const> files,
                  Tokens const& tokens,
                  Forms& forms,
                  Evaluator& evaluator,
                  SchemaAnalyzer& analysis) -> DiagnosticId;

    // Retain loaded sources and overlays for the next compilation.
    void reset_compilation();

    Strings strings_;
    Diagnostics diagnostics_{strings_};
    Sources sources_{strings_};
    MacroExpansions expansions_;
};

} // namespace lispb
