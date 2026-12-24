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
class ModuleLookups {
  public:
    void reserve_modules(std::size_t count);
    void begin_module_imports();
    void add_import(ModuleId provider, TokenId name_token);

    void reserve_macros(std::size_t count);
    void begin_module_macros();
    auto bind_macro(Diagnostics& diagnostics,
                    Tokens const& tokens,
                    Forms const& forms,
                    StringId name,
                    FormId form) -> DiagnosticId;
    auto macro_forms() const -> std::span<FormId const> { return macro_forms_; }

    auto bind(Diagnostics& diagnostics,
              Tokens const& tokens,
              Forms const& forms,
              ModuleId owner_module,
              StringId name,
              FormId declaration_form,
              LanguageKeyword declaration_kind,
              std::uint32_t kind_payload_index) -> DiagnosticId;
    auto lookup(Tokens const& tokens, ModuleId consumer_module, StringId name) const
        -> std::optional<std::size_t>;
    auto lookup_macro(Tokens const& tokens, ModuleId consumer_module, StringId name) const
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
    auto kind_payload_index(std::size_t row) const -> std::uint32_t {
        return kind_payload_indices_[row];
    }

  private:
    auto lookup_local(ModuleId owner_module, StringId name) const -> std::optional<std::size_t>;
    auto lookup_local_macro(ModuleId module, StringId name) const -> std::optional<std::size_t>;
    auto has_local(ModuleId module, StringId name) const -> bool;
    auto lookup_import(Tokens const& tokens, ModuleId consumer_module, StringId name) const
        -> std::optional<ModuleId>;

    std::vector<ModuleId> owner_modules_;
    std::vector<StringId> names_;
    std::vector<FormId> declaration_forms_;
    std::vector<LanguageKeyword> declaration_kinds_;
    std::vector<std::uint32_t> kind_payload_indices_;

    std::vector<ioj::IndexSpan> module_import_spans_;
    std::vector<ModuleId> import_providers_;
    std::vector<TokenId> import_name_tokens_;

    std::vector<ioj::IndexSpan> module_macro_spans_;
    std::vector<StringId> macro_names_;
    std::vector<FormId> macro_forms_;
};
}
