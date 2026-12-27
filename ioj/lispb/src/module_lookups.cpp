#include <lispb/module_lookups.h>

#include <lispb/diagnostics.h>
#include <lispb/error_or.h>
#include <lispb/form_id.h>
#include <lispb/forms.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/module_symbol_id.h>
#include <lispb/resolved_symbol.h>
#include <lispb/semantic_range.h>
#include <lispb/tokens.h>

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace lispb {
namespace {
auto check_macro_signature(Diagnostics& diagnostics,
                           Tokens const& tokens,
                           Forms const& forms,
                           FormId form,
                           std::span<FormId const> children) -> DiagnosticId {
    using Result = DiagnosticId;

    auto const parameter_list{children[2]};
    if (parameter_list.kind() != FormKind::List) {
        return diagnostics.add<DiagnosticKind::ExpectedDefmacroNameParametersExpression>(
            forms.token_span(form));
    }

    auto const keyword{tokens.keyword(forms.token(children[1]))};
    if (keyword && is_reserved_macro_name(*keyword)) {
        return diagnostics.add<DiagnosticKind::InvalidMacroName>(forms.token_span(form));
    }

    auto const parameters{forms.children(parameter_list)};
    auto const count{parameters.size()};
    auto const parameter_name{
        [&forms, &tokens](FormId parameter) { return tokens.text_id(forms.token(parameter)); }};

    for (std::size_t i{}; i < count; ++i) {
        auto const preceding{parameters.first(i)};
        auto token{forms.token(parameters[i])};
        auto word{tokens.keyword(token)};
        if (word == LanguageKeyword::Rest) {
            if (i + 2 != count) {
                return diagnostics.add<DiagnosticKind::RestRequiresOneFinalParameter>(
                    forms.token_span(form));
            }

            ++i;
            token = forms.token(parameters[i]);
            word = tokens.keyword(token);
        }

        auto const parameter{parameters[i]};
        if (parameter.kind() != FormKind::Symbol || word == LanguageKeyword::Rest ||
            std::ranges::contains(preceding, tokens.text_id(token), parameter_name)) {
            return diagnostics.add<DiagnosticKind::InvalidOrDuplicateMacroParameter>(
                forms.token_span(parameter));
        }

        RETURN_IF_ERROR(forms.identifier(diagnostics, parameter, "macro parameter"));
    }

    return {};
}
}

void ModuleLookups::begin_module() {
    declarations_.emplace_back();
    resolved_.emplace_back();

    auto const start{import_providers_.size()};
    module_import_spans_.push_back(declaration_range(start, start));
}

void ModuleLookups::add_import(ModuleId provider, TokenId name_token) {
    import_providers_.push_back(provider);
    import_name_tokens_.push_back(name_token);

    auto& imports{module_import_spans_.back()};
    imports = declaration_range(imports.offset, import_providers_.size());
}

auto ModuleLookups::try_lookup_local(ModuleId module, StringId name) const
    -> std::optional<ModuleSymbolId> {
    auto const& table{declarations(module)};
    auto const count{table.size()};
    auto const* names{table.names()};
    for (std::uint32_t row{}; row < count; ++row) {
        if (names[row] == name) {
            return ModuleSymbolId{module, row};
        }
    }

    return {};
}

auto ModuleLookups::try_lookup(Tokens const& tokens, ModuleId consumer_module, StringId name) const
    -> std::optional<ModuleSymbolId> {
    if (auto local{try_lookup_local(consumer_module, name)}) {
        return local;
    }

    auto const imports{module_import_spans_[consumer_module.value]};
    auto const end{imports.end()};
    for (auto row{imports.offset}; row < end; ++row) {
        if (tokens.text_id(import_name_tokens_[row]) == name) {
            return try_lookup_local(import_providers_[row], name);
        }
    }

    return {};
}

auto ModuleLookups::check_imports(Diagnostics& diagnostics,
                                  Tokens const& tokens,
                                  std::span<StringId const> module_names) const -> DiagnosticId {
    auto const module_count{module_import_spans_.size()};
    for (std::uint32_t module{}; module < module_count; ++module) {
        ModuleId const consumer{module};
        auto const imports{module_import_spans_[module]};
        auto const end{imports.end()};
        for (auto i{imports.offset}; i < end; ++i) {
            auto const provider{import_providers_[i]};
            auto const span{tokens.span(import_name_tokens_[i])};
            auto const name{tokens.text_id(import_name_tokens_[i])};
            auto const id{try_lookup(tokens, consumer, name)};
            if (!id) {
                return diagnostics.add<DiagnosticKind::ModuleDoesNotDefine>(
                    span, module_names[provider.value], name);
            }

            if (id->owner != provider) {
                return diagnostics.add<DiagnosticKind::DuplicateBinding>(span, name);
            }
        }
    }

    return {};
}

auto ModuleLookups::register_symbols(Diagnostics& diagnostics,
                                     Tokens const& tokens,
                                     Forms const& forms,
                                     std::span<FormSpan const> root_form_spans,
                                     bool macros_only) -> DiagnosticId {
    using Result = DiagnosticId;

    auto const module_count{root_form_spans.size()};
    assert(declarations_.size() == module_count);

    for (std::uint32_t module_index{}; module_index < module_count; ++module_index) {
        ModuleId const owner{module_index};
        auto& table{declarations_[module_index]};
        for (auto form : forms.ids(root_form_spans[module_index])) {
            auto const children{form.kind() == FormKind::List ? forms.children(form)
                                                              : std::span<FormId const>{}};
            auto const has_head{!children.empty() && children.front().kind() == FormKind::Symbol};
            auto const word{has_head ? tokens.keyword(forms.token(children.front()))
                                     : std::nullopt};
            if (macros_only && word != LanguageKeyword::Macro) {
                continue;
            }

            auto const binding{macros_only || word == LanguageKeyword::Definition};
            if (binding) {
                auto const expected{macros_only ? 4u : 3u};
                if (children.size() != expected || children[1].kind() != FormKind::Symbol) {
                    return diagnostics.add<DiagnosticKind::InvalidBindingDeclaration>(
                        forms.token_span(form));
                }
            } else {
                if (!word || !is_declaration_form(*word) || children.size() < 2) {
                    auto const head{has_head ? tokens.text_id(forms.token(children.front()))
                                             : StringId{}};
                    return diagnostics.add<DiagnosticKind::UnknownTopLevelLispbDeclaration>(
                        forms.token_span(form), head);
                }

                if (!is_type_declaration(*word)) {
                    continue;
                }
            }

            StringId name;
            if (word == LanguageKeyword::Definition) {
                name = tokens.text_id(forms.token(children[1]));
            } else {
                ASSIGN_OR_RETURN(name,
                                 forms.identifier(diagnostics,
                                                  children[1],
                                                  macros_only ? "binding" : "declaration name"));
            }

            if (macros_only) {
                RETURN_IF_ERROR(check_macro_signature(diagnostics, tokens, forms, form, children));
            }

            if (try_lookup_local(owner, name)) {
                return diagnostics.add<DiagnosticKind::DuplicateBinding>(forms.span(form), name);
            }

            table.reserve(table.size() + 1);
            auto const row{table.unchecked_add_uninitialised(1)};
            table.names()[row] = name;
            table.forms()[row] = form;
            table.keywords()[row] = *word;
        }

        resolved_[module_index].resize(table.size());
    }

    return {};
}

auto ModuleLookups::try_resolved(ModuleSymbolId id) const -> std::optional<ResolvedSymbol> {
    assert(id.owner.value < resolved_.size());
    auto const& slots{resolved_[id.owner.value]};
    assert(id.index < slots.size());
    return slots[id.index];
}

void ModuleLookups::resolve(ModuleSymbolId id, ResolvedSymbol symbol) {
    assert(!try_resolved(id));
    assert((symbol.kind() == ResolvedSymbolKind::Constant &&
            keyword(id) == LanguageKeyword::Definition) ||
           (symbol.kind() == ResolvedSymbolKind::Type && is_type_declaration(keyword(id))));

    resolved_[id.owner.value][id.index] = symbol;
}
}
