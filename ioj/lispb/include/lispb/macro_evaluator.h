#pragma once

#include <ioj/frame_array.h>

#include <lispb/error_or.h>
#include <lispb/indices.h>
#include <lispb/syntax_indices.h>

#include <cstddef>
#include <span>

namespace lispb {
class ModuleLookups;

class MacroEvaluator {
  public:
    MacroEvaluator(Diagnostics& diagnostics,
                   Tokens const& tokens,
                   Forms& forms,
                   MacroExpansions& expansions)
        : diagnostics_{diagnostics}
        , tokens_{tokens}
        , forms_{forms}
        , expansions_{expansions} {}

    [[nodiscard]] auto expand(std::span<FormSpan> root_form_spans,
                              ModuleLookups const& module_lookups) -> DiagnosticId;

  private:
    struct Binding {
        StringId name;
        FormId form;
    };

    auto expand_form(ModuleLookups const& module_lookups,
                     FormId form,
                     unsigned depth,
                     bool authored_root,
                     ExpansionId trace,
                     ioj::FrameArray<FormId>& output,
                     std::size_t& steps) -> DiagnosticId;
    auto expand_into(ModuleLookups const& module_lookups,
                     FormId form,
                     unsigned depth,
                     bool authored_root,
                     ExpansionId& trace,
                     ioj::FrameArray<FormId>& output,
                     std::size_t& steps) -> DiagnosticId;
    auto expand_list(ModuleLookups const& module_lookups,
                     FormId form,
                     std::span<FormId const> original,
                     bool binding,
                     unsigned depth,
                     ExpansionId trace,
                     ioj::FrameArray<FormId>& output,
                     std::size_t& steps) -> DiagnosticId;
    auto traced_syntax(FormId form, ExpansionId trace) -> FormId;
    auto evaluate_macro(FormId form, StringId name, FormId declaration, ExpansionId& expansion)
        -> ErrorOr<FormId>;
    auto evaluate(FormId form, ioj::FrameArray<Binding>& bindings) -> ErrorOr<FormId>;
    auto collect(FormId form, std::span<FormId const> children, ioj::FrameArray<Binding>& bindings)
        -> ErrorOr<FormId>;
    auto quasiquote(FormId form,
                    std::span<FormId const> original,
                    ioj::FrameArray<Binding>& bindings) -> ErrorOr<FormId>;

    Diagnostics& diagnostics_;
    Tokens const& tokens_;
    Forms& forms_;
    MacroExpansions& expansions_;
};
}
