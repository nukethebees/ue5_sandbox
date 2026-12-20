#pragma once

#include <ioj/index_span.h>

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
    auto lookup(Tokens const& tokens, SourceFileId consumer_module, StringId name) const
        -> std::optional<std::size_t>;
    auto lookup_macro(Tokens const& tokens, SourceFileId consumer_module, StringId name) const
        -> std::optional<std::size_t>;
    auto check_imports(Diagnostics& diagnostics,
                       Tokens const& tokens,
                       std::span<StringId const> module_names) const -> DiagnosticId;

    std::vector<SourceFileId> owner_modules;
    std::vector<StringId> names;
    std::vector<FormId> declaration_forms;
    std::vector<LanguageKeyword> declaration_kinds;
    std::vector<std::uint32_t> kind_payload_indices;

    std::vector<ioj::IndexSpan> module_macro_spans;
    std::vector<StringId> macro_names;
    std::vector<FormId> macro_forms;

    std::vector<ioj::IndexSpan> module_import_spans;
    std::vector<SourceFileId> import_providers;
    std::vector<TokenId> import_name_tokens;

  private:
    auto lookup_local(SourceFileId owner_module, StringId name) const -> std::optional<std::size_t>;
    auto lookup_local_macro(SourceFileId module, StringId name) const -> std::optional<std::size_t>;
    auto has_local(SourceFileId module, StringId name) const -> bool;
    auto lookup_import(Tokens const& tokens, SourceFileId consumer_module, StringId name) const
        -> std::optional<SourceFileId>;
};
}
