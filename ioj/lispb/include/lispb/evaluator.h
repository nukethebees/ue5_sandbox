#pragma once

#include <lispb/error_or.h>
#include <lispb/file_bindings.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/signed_magnitude.h>
#include <lispb/syntax_indices.h>
#include <lispb/value_id.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace lispb {
struct MacroDefinition {
    std::vector<StringId> parameters;
    StringId rest;
    FormId body;
};

struct Binding {
    StringId name;
    ValueId value;
};

enum class EvaluationContext : std::uint8_t { ordinary, macro_body };

struct EvaluationScope {
    std::span<Binding const> bindings;
    EvaluationScope const* parent{};
    EvaluationContext context{EvaluationContext::ordinary};
};

class Evaluator {
  public:
    Evaluator(Diagnostics& diagnostics,
              Sources const& sources,
              Tokens& tokens,
              Forms& forms,
              MacroExpansions& expansions)
        : diagnostics_{diagnostics}
        , sources_{sources}
        , tokens_{tokens}
        , forms_{forms}
        , expansions_{expansions} {}

    [[nodiscard]] auto expand_source(SourceFileId file) -> ErrorOr<FormSpan>;
    auto prepare_forms(std::span<FormSpan> root_form_spans,
                       std::span<StringId const> module_names = {}) -> DiagnosticId;

    auto bindings() -> FileBindings& { return bindings_; }

    auto evaluate(FormId form, EvaluationScope const& scope = {}) -> ErrorOr<ValueId>;
    auto syntax_value(FormId form) -> ValueId;
    auto origin(ValueId id) const -> FormId {
        return origins_[static_cast<std::size_t>(id.kind())][id.index()];
    }

    auto integer(ValueId id) const -> SignedMagnitude;
    auto is_float(ValueId id) const -> bool {
        return id.kind() == ValueKind::Float32 || id.kind() == ValueKind::Float64;
    }

    auto float32(ValueId id) const -> float;
    auto float64(ValueId id) const -> double;
    auto float_as_double(ValueId id) const -> double;
    auto boolean(ValueId id) const -> bool;
    auto string(ValueId id) const -> StringId;
    auto quoted(ValueId id) const -> FormId;

    auto integer(FormId form, std::string_view purpose) -> ErrorOr<SignedMagnitude>;
    auto boolean(FormId form, std::string_view purpose) -> ErrorOr<bool>;
    auto bounded_integer(FormId form, std::string_view purpose) -> ErrorOr<int>;
    auto spelling(ValueId id) const -> std::string;

  private:
    enum class DefinitionState : std::uint8_t { pending, resolving, resolved };

    struct Definition {
        DefinitionState state{};
        ValueId value{};
    };

    auto bind_macros(std::span<FormSpan const> root_form_spans,
                     std::span<StringId const> module_names) -> DiagnosticId;
    auto expand_macros(std::span<FormSpan> root_form_spans, std::vector<FileBinding>& definitions)
        -> DiagnosticId;
    auto evaluate_definitions(std::span<FileBinding const> definitions) -> DiagnosticId;

    auto resolve(FileBinding const& binding) -> ErrorOr<ValueId>;
    auto expand_form(FormId form,
                     unsigned depth,
                     ExpansionId trace,
                     std::vector<FormId>& output,
                     std::size_t& steps) -> DiagnosticId;
    auto expand_into(FormId form,
                     unsigned depth,
                     ExpansionId& trace,
                     std::vector<FormId>& output,
                     std::size_t& steps) -> DiagnosticId;
    auto traced_syntax(FormId form, ExpansionId trace) -> FormId;
    auto evaluate_macro(FormId form, MacroDefinition const& definition, ExpansionId& expansion)
        -> ErrorOr<FormId>;
    auto collect(FormId form, EvaluationScope const& scope) -> ErrorOr<ValueId>;
    auto materialize(FormId form, ValueId value) -> FormId;
    auto append(ValueKind kind, FormId origin, std::size_t index) -> ValueId;
    auto expand(FormId form, EvaluationScope const& scope) -> ErrorOr<FormId>;

    Diagnostics& diagnostics_;
    Sources const& sources_;
    Tokens& tokens_;
    Forms& forms_;
    MacroExpansions& expansions_;

    FileBindings bindings_;
    std::vector<MacroDefinition> macros_;
    std::vector<Definition> definitions_;

    std::array<std::vector<FormId>, static_cast<std::size_t>(ValueKind::Syntax) + 1> origins_;
    std::vector<SignedMagnitude> integers_;
    std::vector<float> float32_values_;
    std::vector<double> float64_values_;
    std::vector<std::uint8_t> booleans_;
    std::vector<StringId> strings_;
    std::vector<FormId> quoted_forms_;
};
}
