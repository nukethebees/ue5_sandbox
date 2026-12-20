#include <lispb/module_lookups.h>

#include <lispb/diagnostics.h>
#include <lispb/forms.h>
#include <lispb/language_keyword.h>
#include <lispb/strings.h>
#include <lispb/tokens.h>

namespace lispb {
void ModuleLookups::add_import(SourceFileId provider, TokenId name_token) {
    import_providers_.push_back(provider);
    import_name_tokens_.push_back(name_token);
}

auto ModuleLookups::lookup_local(SourceFileId owner_module, StringId name) const
    -> std::optional<std::size_t> {
    auto const count{names.size()};
    for (std::size_t row{}; row < count; ++row) {
        if (names[row] == name && owner_modules[row] == owner_module) {
            return row;
        }
    }

    return {};
}

auto ModuleLookups::lookup(Tokens const& tokens, SourceFileId consumer_module, StringId name) const
    -> std::optional<std::size_t> {
    if (auto local{lookup_local(consumer_module, name)}) {
        return local;
    }

    auto const count{import_name_tokens_.size()};
    for (std::size_t i{}; i < count; ++i) {
        auto const name_token{import_name_tokens_[i]};
        if (tokens.text_id(name_token) == name && tokens.span(name_token).file == consumer_module) {
            return lookup_local(import_providers_[i], name);
        }
    }

    return {};
}

auto ModuleLookups::check_imports(Diagnostics& diagnostics,
                                  Tokens const& tokens,
                                  std::span<StringId const> module_names) const -> DiagnosticId {
    auto const& strings{diagnostics.strings()};
    auto const count{import_name_tokens_.size()};
    for (std::size_t i{}; i < count; ++i) {
        auto const provider{import_providers_[i]};
        auto const span{tokens.span(import_name_tokens_[i])};
        auto const name{tokens.text_id(import_name_tokens_[i])};
        auto const row{lookup(tokens, span.file, name)};
        if (!row) {
            return diagnostics.add<DiagnosticKind::ModuleDoesNotDefine>(
                span, strings.view(module_names[provider.value]), strings.view(name));
        }

        if (owner_modules[*row] != provider) {
            return diagnostics.add<DiagnosticKind::DuplicateBinding>(span, strings.view(name));
        }
    }

    return {};
}

auto ModuleLookups::bind(Diagnostics& diagnostics,
                         Tokens const& tokens,
                         Forms const& forms,
                         SourceFileId owner_module,
                         StringId name,
                         FormId declaration_form,
                         LanguageKeyword declaration_kind,
                         std::uint32_t kind_payload_index) -> DiagnosticId {
    if (lookup_local(owner_module, name)) {
        return diagnostics.add<DiagnosticKind::DuplicateBinding>(
            forms.span(tokens, declaration_form), diagnostics.strings().view(name));
    }

    owner_modules.push_back(owner_module);
    names.push_back(name);
    declaration_forms.push_back(declaration_form);
    declaration_kinds.push_back(declaration_kind);
    kind_payload_indices.push_back(kind_payload_index);
    return {};
}
}
