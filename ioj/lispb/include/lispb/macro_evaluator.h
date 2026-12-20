#pragma once

#include <lispb/error_or.h>
#include <lispb/file_bindings.h>
#include <lispb/indices.h>
#include <lispb/syntax_indices.h>

#include <cstddef>
#include <span>
#include <vector>

namespace lispb {
class MacroEvaluator {
  public:
    MacroEvaluator(Diagnostics& diagnostics,
                   Sources const& sources,
                   Tokens& tokens,
                   Forms& forms,
                   MacroExpansions& expansions)
        : diagnostics_{diagnostics}
        , sources_{sources}
        , tokens_{tokens}
        , forms_{forms}
        , expansions_{expansions} {}

    [[nodiscard]] auto expand(std::span<FormSpan> root_form_spans,
                              FileBindings& files,
                              std::span<StringId const> module_names = {})
        -> ErrorOr<std::vector<FileBinding>>;

  private:
    struct MacroDefinition {
        std::vector<StringId> parameters;
        StringId rest;
        FormId body;
    };

    struct Binding {
        StringId name;
        FormId form;
    };

    auto macro_definition(FormId form) const -> ErrorOr<MacroDefinition>;
    auto bind_macros(std::span<FormSpan const> root_form_spans,
                     FileBindings& files,
                     std::span<StringId const> module_names) -> DiagnosticId;
    auto expand_form(FileBindings const& files,
                     FormId form,
                     unsigned depth,
                     ExpansionId trace,
                     std::vector<FormId>& output,
                     std::size_t& steps) -> DiagnosticId;
    auto expand_into(FileBindings const& files,
                     FormId form,
                     unsigned depth,
                     ExpansionId& trace,
                     std::vector<FormId>& output,
                     std::size_t& steps) -> DiagnosticId;
    auto traced_syntax(FormId form, ExpansionId trace) -> FormId;
    auto evaluate_macro(FormId form, MacroDefinition const& definition, ExpansionId& expansion)
        -> ErrorOr<FormId>;
    auto evaluate(FormId form, std::vector<Binding>& bindings) -> ErrorOr<FormId>;
    auto collect(FormId form, std::vector<Binding>& bindings) -> ErrorOr<FormId>;
    auto quasiquote(FormId form, std::vector<Binding>& bindings) -> ErrorOr<FormId>;

    Diagnostics& diagnostics_;
    Sources const& sources_;
    Tokens& tokens_;
    Forms& forms_;
    MacroExpansions& expansions_;
    std::vector<MacroDefinition> macros_;
};
}
