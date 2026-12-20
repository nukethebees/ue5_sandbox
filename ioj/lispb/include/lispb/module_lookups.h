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
struct ModuleLookups {
    auto bind(Diagnostics& diagnostics,
              Tokens const& tokens,
              Forms const& forms,
              SourceFileId owner_module,
              StringId name,
              FormId declaration_form,
              LanguageKeyword declaration_kind,
              std::uint32_t kind_payload_index) -> DiagnosticId;
    void add_import(SourceFileId provider, TokenId name_token);
    auto lookup(Tokens const& tokens, SourceFileId consumer_module, StringId name) const
        -> std::optional<std::size_t>;
    auto check_imports(Diagnostics& diagnostics,
                       Tokens const& tokens,
                       std::span<StringId const> module_names) const -> DiagnosticId;

    std::vector<SourceFileId> owner_modules;
    std::vector<StringId> names;
    std::vector<FormId> declaration_forms;
    std::vector<LanguageKeyword> declaration_kinds;
    std::vector<std::uint32_t> kind_payload_indices;

  private:
    auto lookup_local(SourceFileId owner_module, StringId name) const -> std::optional<std::size_t>;

    std::vector<SourceFileId> import_providers_;
    std::vector<TokenId> import_name_tokens_;
};
}
