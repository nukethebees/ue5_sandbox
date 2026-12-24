#include <lispb/module_lookups.h>

#include <lispb/diagnostics.h>
#include <lispb/forms.h>
#include <lispb/language_keyword.h>
#include <lispb/semantic_range.h>
#include <lispb/strings.h>
#include <lispb/tokens.h>

#include <algorithm>
#include <span>

namespace lispb {
void ModuleLookups::reserve_modules(std::size_t count) {
    module_import_spans_.reserve(count);
    module_macro_spans_.reserve(count);
}

void ModuleLookups::begin_module_imports() {
    auto const start{import_providers_.size()};
    module_import_spans_.push_back(declaration_range(start, start));
}

void ModuleLookups::add_import(ModuleId provider, TokenId name_token) {
    import_providers_.push_back(provider);
    import_name_tokens_.push_back(name_token);

    auto& imports{module_import_spans_.back()};
    imports = declaration_range(imports.offset, import_providers_.size());
}

void ModuleLookups::reserve_macros(std::size_t count) {
    macro_names_.reserve(count);
    macro_forms_.reserve(count);
}

void ModuleLookups::begin_module_macros() {
    auto const start{macro_names_.size()};
    module_macro_spans_.push_back(declaration_range(start, start));
}

auto ModuleLookups::bind_macro(Diagnostics& diagnostics,
                               Tokens const& tokens,
                               Forms const& forms,
                               StringId name,
                               FormId form) -> DiagnosticId {
    auto& macros{module_macro_spans_.back()};
    auto const registered{std::span{macro_names_}.subspan(macros.offset, macros.count)};
    if (std::ranges::contains(registered, name)) {
        return diagnostics.add<DiagnosticKind::DuplicateBinding>(forms.span(tokens, form),
                                                                 diagnostics.strings().view(name));
    }

    macro_names_.push_back(name);
    macro_forms_.push_back(form);
    macros = declaration_range(macros.offset, macro_names_.size());
    return {};
}

auto ModuleLookups::lookup_local(ModuleId owner_module, StringId name) const
    -> std::optional<std::size_t> {
    auto const count{declaration_count()};
    for (std::size_t row{}; row < count; ++row) {
        if (names_[row] == name && owner_modules_[row] == owner_module) {
            return row;
        }
    }

    return {};
}

auto ModuleLookups::lookup_local_macro(ModuleId module, StringId name) const
    -> std::optional<std::size_t> {
    auto const macros{module_macro_spans_[module.value]};
    auto const end{macros.end()};
    for (auto row{macros.offset}; row < end; ++row) {
        if (macro_names_[row] == name) {
            return row;
        }
    }

    return {};
}

auto ModuleLookups::has_local(ModuleId module, StringId name) const -> bool {
    return lookup_local_macro(module, name) || lookup_local(module, name);
}

auto ModuleLookups::lookup_import(Tokens const& tokens,
                                  ModuleId consumer_module,
                                  StringId name) const -> std::optional<ModuleId> {
    auto const imports{module_import_spans_[consumer_module.value]};
    auto const end{imports.end()};
    for (auto row{imports.offset}; row < end; ++row) {
        if (tokens.text_id(import_name_tokens_[row]) == name) {
            return import_providers_[row];
        }
    }

    return {};
}

auto ModuleLookups::lookup(Tokens const& tokens, ModuleId consumer_module, StringId name) const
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
                                 ModuleId consumer_module,
                                 StringId name) const -> std::optional<std::size_t> {
    if (auto local{lookup_local_macro(consumer_module, name)}) {
        return local;
    }

    auto const provider{lookup_import(tokens, consumer_module, name)};
    if (provider) {
        return lookup_local_macro(*provider, name);
    }

    return {};
}

auto ModuleLookups::check_imports(Diagnostics& diagnostics,
                                  Tokens const& tokens,
                                  std::span<StringId const> module_names) const -> DiagnosticId {
    auto const& strings{diagnostics.strings()};
    auto const module_count{module_import_spans_.size()};
    for (std::uint32_t module{}; module < module_count; ++module) {
        ModuleId const consumer{module};
        auto const imports{module_import_spans_[module]};
        auto const end{imports.end()};
        for (auto i{imports.offset}; i < end; ++i) {
            auto const provider{import_providers_[i]};
            auto const span{tokens.span(import_name_tokens_[i])};
            auto const name{tokens.text_id(import_name_tokens_[i])};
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
                         ModuleId owner_module,
                         StringId name,
                         FormId declaration_form,
                         LanguageKeyword declaration_kind,
                         std::uint32_t kind_payload_index) -> DiagnosticId {
    if (has_local(owner_module, name)) {
        return diagnostics.add<DiagnosticKind::DuplicateBinding>(
            forms.span(tokens, declaration_form), diagnostics.strings().view(name));
    }

    owner_modules_.push_back(owner_module);
    names_.push_back(name);
    declaration_forms_.push_back(declaration_form);
    declaration_kinds_.push_back(declaration_kind);
    kind_payload_indices_.push_back(kind_payload_index);
    return {};
}
}
