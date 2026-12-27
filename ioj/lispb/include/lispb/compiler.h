#pragma once
#include <lispb/diagnostics.h>
#include <lispb/error_or.h>
#include <lispb/indices.h>
#include <lispb/macro_expansions.h>
#include <lispb/output_files.h>
#include <lispb/sources.h>
#include <lispb/strings.h>
#include <lispb/syntax_indices.h>

#include <filesystem>
#include <span>

namespace lispb {
class ModuleLookups;

class Compiler {
  public:
    Compiler() = default;
    Compiler(Compiler const&) = delete;
    Compiler(Compiler&&) = delete;
    auto operator=(Compiler const&) -> Compiler& = delete;
    auto operator=(Compiler&&) -> Compiler& = delete;

    auto strings() -> Strings& { return strings_; }
    auto diagnostics() -> Diagnostics& { return diagnostics_; }
    auto diagnostics() const -> Diagnostics const& { return diagnostics_; }
    auto sources() -> Sources& { return sources_; }
    auto sources() const -> Sources const& { return sources_; }
    auto expansions() -> MacroExpansions& { return expansions_; }
    auto expansions() const -> MacroExpansions const& { return expansions_; }
    auto compile(std::span<std::filesystem::path const> sources,
                 std::filesystem::path const& path_base) -> ErrorOr<OutputFiles>;

  private:
    auto load_modules(std::span<StringId> module_names,
                      std::span<std::filesystem::path const> paths,
                      std::filesystem::path const& path_base) -> DiagnosticId;
    auto process_imports(Tokens const& tokens,
                         Forms const& forms,
                         std::span<FormSpan> root_form_spans,
                         std::span<StringId const> module_names,
                         ModuleLookups& module_lookups) -> DiagnosticId;

    void reset_compilation();

    Strings strings_;
    Diagnostics diagnostics_{strings_};
    Sources sources_{strings_};
    MacroExpansions expansions_;
};

} // namespace lispb
