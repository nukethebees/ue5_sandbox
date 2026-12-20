#include <lispb/file_bindings.h>

#include <lispb/diagnostics.h>
#include <lispb/error_or.h>
#include <lispb/forms.h>
#include <lispb/language_keyword.h>
#include <lispb/sources.h>
#include <lispb/strings.h>
#include <lispb/tokens.h>

#include <algorithm>

namespace lispb {
auto FileBindings::process_imports(Diagnostics& diagnostics,
                                   Sources const& sources,
                                   Tokens const& tokens,
                                   Forms const& forms,
                                   std::span<FormSpan> root_form_spans,
                                   std::span<StringId const> module_names) -> DiagnosticId {
    using Result = DiagnosticId;

    for (auto& root_form_span : root_form_spans) {
        for (auto root : forms.ids(root_form_span)) {
            if (forms.head_keyword(tokens, root) != LanguageKeyword::ImportNames) {
                break;
            }

            auto const children{forms.children(root)};
            if (children.size() < 3) {
                return diagnostics.add<DiagnosticKind::ExpectedImportModuleName>(
                    forms.token_span(tokens, root));
            }

            auto module{forms.text_id(diagnostics, sources, tokens, children[1], "import module")};
            RETURN_IF_ERROR(module);

            auto const provider{std::ranges::find(module_names, *module)};
            if (provider == module_names.end()) {
                return diagnostics.add<DiagnosticKind::UnknownLispbModule>(
                    forms.token_span(tokens, children[1]), sources.strings().view(*module));
            }

            SourceFileId const source{static_cast<std::uint32_t>(provider - module_names.begin())};
            for (auto requested : children.subspan(2)) {
                RETURN_IF_ERROR(
                    forms.identifier(diagnostics, sources, tokens, requested, "import name"));
                import_provider_.push_back(source);
                import_name_.push_back(forms.token(requested));
            }

            ++root_form_span.offset;
            --root_form_span.count;
        }
    }

    return {};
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
