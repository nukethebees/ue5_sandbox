#pragma once
#include <lispb/error_or.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/signed_magnitude.h>
#include <lispb/syntax/handle_range.h>
#include <lispb/syntax/indices.h>
#include <lispb/syntax/source_span.h>
#include <lispb/value_id.h>

#include <array>
#include <cstdint>
#include <map>
#include <optional>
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

struct EvaluationScope {
    std::span<Binding const> bindings;
    EvaluationScope const* parent{};
};

enum class BindingKind : std::uint8_t { value, macro, declaration };
enum class DefinitionState : std::uint8_t { pending, resolving, resolved };

struct FileBinding {
    BindingKind kind;
    StringId name;
    FormId form;
    LanguageKeyword declaration_keyword{};
    SourceFileId source{};
    DefinitionState state{};
    ValueId value{};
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

    auto expansions() -> MacroExpansions& { return expansions_; }
    [[nodiscard]] auto expand_source(SourceFileId file) -> ErrorOr<HandleRange>;
    [[nodiscard]] auto expand_forms(HandleRange roots) -> ErrorOr<HandleRange>;

    auto bind(SourceFileId file,
              StringId name,
              BindingKind kind,
              FormId form,
              LanguageKeyword declaration_keyword = {}) -> ErrorOr<BindingId>;
    auto bind_macro(SourceFileId file, StringId name, FormId form, MacroDefinition definition)
        -> DiagnosticId;
    auto macro(BindingId id) const -> MacroDefinition const& { return macros_.at(id); }
    auto import(SourceFileId file, BindingId id, FormId at) -> DiagnosticId;
    auto lookup(SourceFileId file, StringId name) const -> std::optional<BindingId>;
    auto binding(BindingId id) const -> FileBinding const& { return definitions_[id.value]; }

    auto resolve(BindingId id) -> ErrorOr<ValueId>;
    auto evaluate(FormId form, EvaluationScope const& scope = {}) -> ErrorOr<ValueId>;
    auto syntax_value(FormId form) -> ValueId;
    auto origin(ValueId id) const -> FormId {
        return origins_[static_cast<std::size_t>(id.kind())][id.index()];
    }

    auto integer(ValueId id) const -> SignedMagnitude;
    auto is_float(ValueId id) const -> bool {
        return id.kind() == ValueKind::float32 || id.kind() == ValueKind::float64;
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
    auto number(FormId form, std::string_view purpose) -> ErrorOr<double>;
    auto spelling(ValueId id) const -> std::string;

  private:
    [[nodiscard]] auto expand_expression(FormId form) -> ErrorOr<FormId>;
    auto collect(FormId form, EvaluationScope const& scope) -> ErrorOr<ValueId>;
    auto materialize(FormId form, ValueId value) -> FormId;
    auto append(ValueKind kind, FormId origin, std::size_t index) -> ValueId;
    auto expand(FormId form, unsigned depth, EvaluationScope const& scope) -> ErrorOr<FormId>;

    auto fresh_symbol(SourceSpan span) -> FormId;

    Diagnostics& diagnostics_;
    Sources const& sources_;
    Tokens& tokens_;
    Forms& forms_;
    MacroExpansions& expansions_;

    std::uint64_t next_symbol_{};
    unsigned macro_depth_{};

    std::vector<FileBinding> definitions_;
    std::map<BindingId, MacroDefinition> macros_;
    std::vector<std::map<StringId, BindingId>> scopes_;

    std::array<std::vector<FormId>, static_cast<std::size_t>(ValueKind::syntax) + 1> origins_;
    std::vector<SignedMagnitude> integers_;
    std::vector<float> float32_values_;
    std::vector<double> float64_values_;
    std::vector<std::uint8_t> booleans_;
    std::vector<StringId> strings_;
    std::vector<FormId> quoted_forms_;
};
}
