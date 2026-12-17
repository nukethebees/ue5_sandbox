#pragma once
#include <lispb/compiled_target.h>
#include <lispb/diagnostics.h>
#include <lispb/project_module_id.h>
#include <lispb/strings.h>
#include <lispb/syntax/macro_expansions.h>
#include <lispb/syntax/sources.h>

namespace lispb {
class Project;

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
    // Retain loaded sources and overlays for the next compilation.
    void reset_compilation();

    Strings strings_;
    Diagnostics diagnostics_{strings_};
    Sources sources_{strings_};
    MacroExpansions expansions_;
};

} // namespace lispb
