#pragma once

#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/semantic_indices.h>
#include <lispb/syntax_indices.h>

#include <cstdint>
#include <span>
#include <vector>

namespace lispb {
struct FileBinding {
    SourceFileId source;
    StringId name;
    FormId form;
    LanguageKeyword keyword;
    TypeId type{};
    std::uint32_t index{};
};

class FileBindings {
  public:
    auto bind(Diagnostics& diagnostics,
              Tokens const& tokens,
              Forms const& forms,
              FileBinding binding) -> DiagnosticId;
    auto process_imports(Diagnostics& diagnostics,
                         Sources const& sources,
                         Tokens const& tokens,
                         Forms const& forms,
                         std::span<FormSpan> root_form_spans,
                         std::span<StringId const> module_names) -> DiagnosticId;
    auto lookup(SourceFileId file, StringId name) const -> FileBinding const*;
    auto check_imports(Diagnostics& diagnostics,
                       Tokens const& tokens,
                       Forms const& forms,
                       std::span<StringId const> module_names) const -> DiagnosticId;
    auto entries() const -> std::span<FileBinding const> { return bindings_; }

  private:
    struct Import {
        SourceFileId consumer;
        SourceFileId provider;
        StringId name;
        FormId requested;
    };

    auto local_binding(SourceFileId file, StringId name) const -> FileBinding const*;

    std::vector<FileBinding> bindings_;
    std::vector<Import> imports_;
};
}
