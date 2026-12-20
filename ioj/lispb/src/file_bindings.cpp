#include <lispb/file_bindings.h>

#include <lispb/diagnostics.h>
#include <lispb/error_or.h>
#include <lispb/forms.h>
#include <lispb/sources.h>
#include <lispb/strings.h>
#include <lispb/tokens.h>

#include <algorithm>

namespace lispb {
auto FileBindings::record_import(Diagnostics& diagnostics,
                                 Sources const& sources,
                                 Tokens const& tokens,
                                 Forms const& forms,
                                 FormId form,
                                 std::span<StringId const> module_names) -> DiagnosticId {
    using Result = DiagnosticId;

    if (module_names.empty()) {
        return {};
    }

    auto const file{forms.token_span(tokens, form).file};
    auto const children{forms.children(form)};
    if (children.size() < 3) {
        return diagnostics.add<DiagnosticKind::ExpectedImportModuleName>(
            forms.token_span(tokens, form));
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
        auto name{forms.identifier(diagnostics, sources, tokens, requested, "import name")};
        RETURN_IF_ERROR(name);

        imports_.push_back({file, source, *name, requested});
    }

    return {};
}

auto FileBindings::local_binding(SourceFileId file, StringId name) const -> FileBinding const* {
    for (auto const& binding : bindings_) {
        if (binding.source == file && binding.name == name) {
            return &binding;
        }
    }

    return nullptr;
}

auto FileBindings::lookup(SourceFileId file, StringId name) const -> FileBinding const* {
    if (auto local{local_binding(file, name)}) {
        return local;
    }

    for (auto const& item : imports_) {
        if (item.consumer == file && item.name == name) {
            return local_binding(item.provider, name);
        }
    }

    return nullptr;
}

auto FileBindings::check_imports(Diagnostics& diagnostics,
                                 Tokens const& tokens,
                                 Forms const& forms,
                                 std::span<StringId const> module_names) const -> DiagnosticId {
    auto const& strings{diagnostics.strings()};
    for (auto const& [consumer, provider, name, requested] : imports_) {
        auto const binding{local_binding(provider, name)};
        if (!binding) {
            return diagnostics.add<DiagnosticKind::ModuleDoesNotDefine>(
                forms.token_span(tokens, requested),
                strings.view(module_names[provider.value]),
                strings.view(name));
        }

        if (lookup(consumer, name) != binding) {
            return diagnostics.add<DiagnosticKind::DuplicateBinding>(forms.span(tokens, requested),
                                                                     strings.view(name));
        }
    }

    return {};
}

auto FileBindings::bind(Diagnostics& diagnostics,
                        Tokens const& tokens,
                        Forms const& forms,
                        FileBinding binding) -> DiagnosticId {
    if (local_binding(binding.source, binding.name)) {
        return diagnostics.add<DiagnosticKind::DuplicateBinding>(
            forms.span(tokens, binding.form), diagnostics.strings().view(binding.name));
    }

    bindings_.push_back(binding);
    return {};
}
}
