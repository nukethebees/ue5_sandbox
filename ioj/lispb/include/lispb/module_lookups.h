#pragma once

#include <ioj/index_span.h>

#include <lispb/indices.h>
#include <lispb/module_declarations.h>
#include <lispb/syntax_indices.h>

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace lispb {
struct DeclarationId {
    ModuleId module;
    std::uint32_t row;
};

class ModuleLookups {
  public:
    void begin_module();
    void add_import(ModuleId provider, TokenId name_token);

    auto register_symbols(Diagnostics& diagnostics,
                          Tokens const& tokens,
                          Forms const& forms,
                          std::span<FormSpan const> root_form_spans,
                          bool macros_only) -> DiagnosticId;
    auto lookup(Tokens const& tokens, ModuleId consumer_module, StringId name) const
        -> std::optional<DeclarationId>;
    auto check_imports(Diagnostics& diagnostics,
                       Tokens const& tokens,
                       std::span<StringId const> module_names) const -> DiagnosticId;

    auto declarations(ModuleId module) const -> ModuleDeclarations const& {
        return declarations_[module.value];
    }

  private:
    auto lookup_local(ModuleId module, StringId name) const -> std::optional<DeclarationId>;

    std::vector<ModuleDeclarations> declarations_;

    std::vector<ioj::IndexSpan> module_import_spans_;
    std::vector<ModuleId> import_providers_;
    std::vector<TokenId> import_name_tokens_;
};
}
