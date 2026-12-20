#include <lispb/file_bindings.h>

#include <lispb/diagnostics.h>
#include <lispb/forms.h>
#include <lispb/language_keyword.h>
#include <lispb/strings.h>
#include <lispb/tokens.h>

namespace lispb {
void FileBindings::add_import(SourceFileId provider, TokenId name) {
    import_provider_.push_back(provider);
    import_name_.push_back(name);
}

auto FileBindings::local_binding(SourceFileId owner, StringId symbol) const
    -> std::optional<std::size_t> {
    auto const count{name.size()};
    for (std::size_t row{}; row < count; ++row) {
        if (name[row] == symbol && file[row] == owner) {
            return row;
        }
    }

    return {};
}

auto FileBindings::lookup(Tokens const& tokens, SourceFileId consumer, StringId symbol) const
    -> std::optional<std::size_t> {
    if (auto local{local_binding(consumer, symbol)}) {
        return local;
    }

    auto const count{import_name_.size()};
    for (std::size_t i{}; i < count; ++i) {
        auto const requested{import_name_[i]};
        if (tokens.text_id(requested) == symbol && tokens.span(requested).file == consumer) {
            return local_binding(import_provider_[i], symbol);
        }
    }

    return {};
}

auto FileBindings::check_imports(Diagnostics& diagnostics,
                                 Tokens const& tokens,
                                 std::span<StringId const> module_names) const -> DiagnosticId {
    auto const& strings{diagnostics.strings()};
    auto const count{import_name_.size()};
    for (std::size_t i{}; i < count; ++i) {
        auto const provider{import_provider_[i]};
        auto const span{tokens.span(import_name_[i])};
        auto const symbol{tokens.text_id(import_name_[i])};
        auto const row{lookup(tokens, span.file, symbol)};
        if (!row) {
            return diagnostics.add<DiagnosticKind::ModuleDoesNotDefine>(
                span, strings.view(module_names[provider.value]), strings.view(symbol));
        }

        if (file[*row] != provider) {
            return diagnostics.add<DiagnosticKind::DuplicateBinding>(span, strings.view(symbol));
        }
    }

    return {};
}

auto FileBindings::bind(Diagnostics& diagnostics,
                        Tokens const& tokens,
                        Forms const& forms,
                        SourceFileId owner,
                        StringId symbol,
                        FormId expression,
                        LanguageKeyword kind,
                        std::uint32_t binding_index) -> DiagnosticId {
    if (local_binding(owner, symbol)) {
        return diagnostics.add<DiagnosticKind::DuplicateBinding>(
            forms.span(tokens, expression), diagnostics.strings().view(symbol));
    }

    file.push_back(owner);
    name.push_back(symbol);
    form.push_back(expression);
    keyword.push_back(kind);
    index.push_back(binding_index);
    return {};
}
}
