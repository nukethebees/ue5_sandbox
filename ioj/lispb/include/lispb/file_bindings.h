#pragma once

#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/syntax_indices.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace lispb {
struct FileBindings {
    auto bind(Diagnostics& diagnostics,
              Tokens const& tokens,
              Forms const& forms,
              SourceFileId owner,
              StringId symbol,
              FormId expression,
              LanguageKeyword kind,
              std::uint32_t binding_index) -> DiagnosticId;
    auto process_imports(Diagnostics& diagnostics,
                         Sources const& sources,
                         Tokens const& tokens,
                         Forms const& forms,
                         std::span<FormSpan> root_form_spans,
                         std::span<StringId const> module_names) -> DiagnosticId;
    auto lookup(Tokens const& tokens, SourceFileId consumer, StringId symbol) const
        -> std::optional<std::size_t>;
    auto check_imports(Diagnostics& diagnostics,
                       Tokens const& tokens,
                       std::span<StringId const> module_names) const -> DiagnosticId;

    std::vector<SourceFileId> file;
    std::vector<StringId> name;
    std::vector<FormId> form;
    std::vector<LanguageKeyword> keyword;
    std::vector<std::uint32_t> index;

  private:
    auto local_binding(SourceFileId owner, StringId symbol) const -> std::optional<std::size_t>;

    std::vector<SourceFileId> import_provider_;
    std::vector<TokenId> import_name_;
};
}
