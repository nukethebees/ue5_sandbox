#pragma once
#include <lispb/compilation.h>
#include <lispb/diagnostics.h>
#include <lispb/error_or.h>
#include <lispb/indices.h>
#include <lispb/macro_expansions.h>
#include <lispb/sources.h>
#include <lispb/strings.h>

#include <filesystem>
#include <span>
#include <string_view>

namespace lispb {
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
    auto load_files(std::span<StringId> names,
                    std::span<std::filesystem::path const> paths,
                    std::filesystem::path const& path_base) -> DiagnosticId;

    void reset_compilation();

    Strings strings_;
    Diagnostics diagnostics_{strings_};
    Sources sources_{strings_};
    MacroExpansions expansions_;
};

} // namespace lispb
