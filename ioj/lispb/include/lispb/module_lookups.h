#pragma once

#include <ioj/index_span.h>

#include <lispb/form_id.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/module_declarations.h>
#include <lispb/module_symbol_id.h>
#include <lispb/resolved_symbol.h>
#include <lispb/syntax_indices.h>

#include <cassert>
#include <optional>
#include <span>
#include <vector>

namespace lispb {
class ModuleLookups {
  public:
    void begin_module();
    void add_import(ModuleId provider, TokenId name_token);

    auto register_symbols(Diagnostics& diagnostics,
                          Tokens const& tokens,
                          Forms const& forms,
                          std::span<FormSpan const> root_form_spans,
                          bool macros_only) -> DiagnosticId;
    auto try_lookup(Tokens const& tokens, ModuleId consumer_module, StringId name) const
        -> std::optional<ModuleSymbolId>;
    auto check_imports(Diagnostics& diagnostics,
                       Tokens const& tokens,
                       std::span<StringId const> module_names) const -> DiagnosticId;

    auto try_resolved(ModuleSymbolId id) const -> std::optional<ResolvedSymbol>;
    auto resolved(ModuleSymbolId id) const -> ResolvedSymbol;
    void resolve(ModuleSymbolId id, ResolvedSymbol symbol);

    auto form(ModuleSymbolId id) const -> FormId { return symbol_table(id).forms()[id.index]; }
    auto name(ModuleSymbolId id) const -> StringId { return symbol_table(id).names()[id.index]; }
    auto keyword(ModuleSymbolId id) const -> LanguageKeyword {
        return symbol_table(id).keywords()[id.index];
    }

    auto declarations(ModuleId module) const -> ModuleDeclarations const& {
        assert(module.value < declarations_.size());
        return declarations_[module.value];
    }

  private:
    auto try_lookup_local(ModuleId module, StringId name) const -> std::optional<ModuleSymbolId>;

    auto symbol_table(ModuleSymbolId id) const -> ModuleDeclarations const& {
        auto const& table{declarations(id.owner)};
        assert(id.index < table.size());
        return table;
    }

    std::vector<ModuleDeclarations> declarations_;
    std::vector<std::vector<std::optional<ResolvedSymbol>>> resolved_;

    std::vector<ioj::IndexSpan> module_import_spans_;
    std::vector<ModuleId> import_providers_;
    std::vector<TokenId> import_name_tokens_;
};
}
