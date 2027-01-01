#pragma once
#include <ioj/strings.h>

#include <bee/diagnostics.h>
#include <bee/error_or.h>
#include <bee/indices.h>
#include <bee/macro_expansions.h>
#include <bee/output_files.h>
#include <bee/sources.h>
#include <bee/syntax_indices.h>

#include <span>
#include <string_view>

namespace bee {
class ModuleLookups;

class Compiler {
  public:
    Compiler() = default;
    Compiler(Compiler const&) = delete;
    Compiler(Compiler&&) = delete;
    auto operator=(Compiler const&) -> Compiler& = delete;
    auto operator=(Compiler&&) -> Compiler& = delete;

    auto strings() -> ioj::Strings& { return strings_; }
    auto diagnostics() -> Diagnostics& { return diagnostics_; }
    auto diagnostics() const -> Diagnostics const& { return diagnostics_; }
    auto sources() -> Sources& { return sources_; }
    auto sources() const -> Sources const& { return sources_; }
    auto expansions() const -> MacroExpansions const& { return expansions_; }
    auto compile(std::span<std::string_view const> sources, std::string_view path_base)
        -> ErrorOr<OutputFiles>;

  private:
    auto load_modules(std::span<StringId> module_names,
                      std::span<std::string_view const> paths,
                      std::string_view path_base) -> DiagnosticId;
    auto process_imports(Forms const& forms,
                         std::span<FormSpan> root_form_spans,
                         std::span<StringId const> module_names,
                         ModuleLookups& module_lookups) -> DiagnosticId;

    ioj::Strings strings_;
    Diagnostics diagnostics_{strings_};
    Sources sources_{strings_};
    MacroExpansions expansions_;
};

} // namespace bee
