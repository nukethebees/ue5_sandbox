#pragma once

#include <lispb/error_or.h>
#include <lispb/indices.h>
#include <lispb/syntax_indices.h>

#include <cstddef>
#include <span>
#include <vector>

namespace lispb {
class ModuleLookups;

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

    [[nodiscard]] auto expand(std::span<FormSpan> root_form_spans, ModuleLookups& module_lookups)
        -> DiagnosticId;

  private:
    struct Binding {
        StringId name;
        FormId form;
    };

    auto validate_macro(FormId form, std::span<FormId const> children) const -> DiagnosticId;
    auto bind_macros(std::span<FormSpan const> root_form_spans, ModuleLookups& module_lookups)
        -> DiagnosticId;
    auto expand_form(ModuleLookups const& module_lookups,
                     FormId form,
                     unsigned depth,
                     bool authored_root,
                     ExpansionId trace,
                     std::vector<FormId>& output,
                     std::size_t& steps) -> DiagnosticId;
    auto expand_into(ModuleLookups const& module_lookups,
                     FormId form,
                     unsigned depth,
                     bool authored_root,
                     ExpansionId& trace,
                     std::vector<FormId>& output,
                     std::size_t& steps) -> DiagnosticId;
    auto expand_list(ModuleLookups const& module_lookups,
                     FormId form,
                     std::size_t count,
                     bool binding,
                     unsigned depth,
                     ExpansionId trace,
                     std::vector<FormId>& output,
                     std::size_t& steps) -> DiagnosticId;
    auto traced_syntax(FormId form, ExpansionId trace) -> FormId;
    auto evaluate_macro(FormId form, StringId name, FormId declaration, ExpansionId& expansion)
        -> ErrorOr<FormId>;
    auto evaluate(FormId form, std::vector<Binding>& bindings) -> ErrorOr<FormId>;
    auto collect(FormId form, std::span<FormId const> children, std::vector<Binding>& bindings)
        -> ErrorOr<FormId>;
    auto quasiquote(FormId form, std::size_t count, std::vector<Binding>& bindings)
        -> ErrorOr<FormId>;

    Diagnostics& diagnostics_;
    Sources const& sources_;
    Tokens& tokens_;
    Forms& forms_;
    MacroExpansions& expansions_;
};
}
