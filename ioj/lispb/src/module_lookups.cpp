#include <lispb/module_lookups.h>

#include <lispb/diagnostics.h>
#include <lispb/forms.h>
#include <lispb/language_keyword.h>
#include <lispb/strings.h>
#include <lispb/tokens.h>

namespace lispb {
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

auto ModuleLookups::lookup_local_macro(SourceFileId module, StringId name) const
    -> std::optional<std::size_t> {
    auto const macros{module_macro_spans[module.value]};
    auto const end{macros.end()};
    for (auto row{macros.offset}; row < end; ++row) {
        if (macro_names[row] == name) {
            return row;
        }
    }

    return {};
}

auto ModuleLookups::has_local(SourceFileId module, StringId name) const -> bool {
    return lookup_local_macro(module, name) || lookup_local(module, name);
}

auto ModuleLookups::lookup_import(Tokens const& tokens,
                                  SourceFileId consumer_module,
                                  StringId name) const -> std::optional<SourceFileId> {
    auto const imports{module_import_spans[consumer_module.value]};
    auto const end{imports.end()};
    for (auto row{imports.offset}; row < end; ++row) {
        if (tokens.text_id(import_name_tokens[row]) == name) {
            return import_providers[row];
        }
    }

    return {};
}

auto ModuleLookups::lookup(Tokens const& tokens, SourceFileId consumer_module, StringId name) const
    -> std::optional<std::size_t> {
    if (auto local{lookup_local(consumer_module, name)}) {
        return local;
    }

    auto const provider{lookup_import(tokens, consumer_module, name)};
    if (provider && !lookup_local_macro(consumer_module, name)) {
        return lookup_local(*provider, name);
    }

    return {};
}

auto ModuleLookups::lookup_macro(Tokens const& tokens,
                                 SourceFileId consumer_module,
                                 StringId name) const -> std::optional<std::size_t> {
    if (auto local{lookup_local_macro(consumer_module, name)}) {
        return local;
    }

    auto const provider{lookup_import(tokens, consumer_module, name)};
    if (provider && !lookup_local(consumer_module, name)) {
        return lookup_local_macro(*provider, name);
    }

    return {};
}

auto ModuleLookups::check_imports(Diagnostics& diagnostics,
                                  Tokens const& tokens,
                                  std::span<StringId const> module_names) const -> DiagnosticId {
    auto const& strings{diagnostics.strings()};
    auto const count{module_import_spans.size()};
    for (std::uint32_t module{}; module < count; ++module) {
        SourceFileId const consumer{module};
        auto const imports{module_import_spans[module]};
        auto const end{imports.end()};
        for (auto i{imports.offset}; i < end; ++i) {
            auto const provider{import_providers[i]};
            auto const span{tokens.span(import_name_tokens[i])};
            auto const name{tokens.text_id(import_name_tokens[i])};
            auto const owner{has_local(consumer, name) ? consumer
                                                       : *lookup_import(tokens, consumer, name)};

            if (owner != provider) {
                return diagnostics.add<DiagnosticKind::DuplicateBinding>(span, strings.view(name));
            }

            if (!has_local(provider, name)) {
                return diagnostics.add<DiagnosticKind::ModuleDoesNotDefine>(
                    span, strings.view(module_names[provider.value]), strings.view(name));
            }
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
    if (has_local(owner_module, name)) {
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
