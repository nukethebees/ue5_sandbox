#pragma once
#include <lispb/compilation.h>
#include <lispb/diagnostics.h>
#include <lispb/error_or.h>
#include <lispb/indices.h>
#include <lispb/macro_expansions.h>
#include <lispb/sources.h>
#include <lispb/strings.h>
#include <lispb/syntax_indices.h>

#include <filesystem>
#include <span>
#include <string_view>

namespace lispb {
class Evaluator;
namespace compilation_files {
struct View;
}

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
    auto compile(std::span<std::filesystem::path const> sources,
                 std::filesystem::path const& path_base,
                 std::filesystem::path const& documentation_path = {},
                 std::span<std::string_view const> documentation_roots = {})
        -> ErrorOr<Compilation>;

  private:
    enum class ImportPass { definitions, declarations };

    auto load_files(compilation_files::View const& files,
                    std::span<std::filesystem::path const> paths,
                    std::filesystem::path const& path_base) -> DiagnosticId;
    auto scan(compilation_files::View const& files, Tokens& tokens) -> DiagnosticId;
    auto parse(compilation_files::View const& files, Tokens& tokens, Forms& forms) -> DiagnosticId;
    auto resolve_imports(compilation_files::View const& files,
                         Tokens const& tokens,
                         Forms const& forms,
                         Evaluator& evaluator,
                         ImportPass pass) -> DiagnosticId;

    void reset_compilation();

    Strings strings_;
    Diagnostics diagnostics_{strings_};
    Sources sources_{strings_};
    MacroExpansions expansions_;
};

} // namespace lispb
