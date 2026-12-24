#pragma once

#include <ioj/index_span.h>

#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/syntax_indices.h>

#include <cstddef>
#include <optional>
#include <span>
#include <vector>

namespace lispb {
class ModuleLookups {
  public:
    void begin_module_imports();
    void add_import(ModuleId provider, TokenId name_token);

    auto register_symbols(Diagnostics& diagnostics,
                          Sources const& sources,
                          Tokens const& tokens,
                          Forms const& forms,
                          std::span<FormSpan const> root_form_spans,
                          bool macros_only) -> DiagnosticId;
    auto lookup(Tokens const& tokens, ModuleId consumer_module, StringId name) const
        -> std::optional<std::size_t>;
    auto check_imports(Diagnostics& diagnostics,
                       Tokens const& tokens,
                       std::span<StringId const> module_names) const -> DiagnosticId;

    auto declaration_count() const -> std::size_t { return names_.size(); }
    auto owner_module(std::size_t row) const -> ModuleId { return owner_modules_[row]; }
    auto name(std::size_t row) const -> StringId { return names_[row]; }
    auto declaration_form(std::size_t row) const -> FormId { return declaration_forms_[row]; }
    auto declaration_kind(std::size_t row) const -> LanguageKeyword {
        return declaration_kinds_[row];
    }

  private:
    auto lookup_local(ModuleId owner_module, StringId name) const -> std::optional<std::size_t>;

    std::vector<ModuleId> owner_modules_;
    std::vector<StringId> names_;
    std::vector<FormId> declaration_forms_;
    std::vector<LanguageKeyword> declaration_kinds_;

    std::vector<ioj::IndexSpan> module_import_spans_;
    std::vector<ModuleId> import_providers_;
    std::vector<TokenId> import_name_tokens_;
};
}
