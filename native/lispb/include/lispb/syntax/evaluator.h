#pragma once
#include <lispb/indices.h>
#include <lispb/signed_magnitude.h>
#include <lispb/syntax/indices.h>
#include <lispb/value_id.h>

#include <array>
#include <map>
#include <optional>
#include <span>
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
struct FileBinding;
using BindingId = Index<FileBinding>;
enum class DefinitionState : std::uint8_t { pending, resolving, resolved };

struct FileBinding {
    BindingKind kind;
    StringId name;
    FormId form;
    DefinitionState state{};
    ValueId value{};
};

class Evaluator {
  public:
    explicit Evaluator(Syntax& syntax)
        : syntax_{syntax} {}
    void clear();
    auto bind(SourceFileId file, StringId name, BindingKind kind, FormId form) -> BindingId;
    void bind_macro(SourceFileId file, StringId name, FormId form, MacroDefinition definition);
    auto macro(BindingId id) const -> MacroDefinition const& { return macros_.at(id); }
    void import(SourceFileId file, BindingId binding, FormId at);
    auto lookup(SourceFileId file, StringId name) const -> std::optional<BindingId>;
    auto binding(BindingId id) const -> FileBinding const& { return definitions_[id.value]; }
    auto resolve(BindingId id) -> ValueId;
    auto evaluate(FormId form, EvaluationScope const& scope = {}) -> ValueId;
    auto syntax_value(FormId form) -> ValueId;
    auto kind(ValueId id) const -> ValueKind { return id.kind(); }
    auto origin(ValueId id) const -> FormId {
        return origins_[static_cast<std::size_t>(id.kind())][id.index()];
    }
    auto integer(ValueId id) const -> SignedMagnitude;
    auto is_floating(ValueId id) const -> bool {
        return kind(id) == ValueKind::single || kind(id) == ValueKind::floating;
    }
    auto single(ValueId id) const -> float;
    auto floating(ValueId id) const -> double;
    auto boolean(ValueId id) const -> bool;
    auto string(ValueId id) const -> StringId;
    auto quoted(ValueId id) const -> FormId;
    auto integer(FormId form, std::string_view purpose) -> SignedMagnitude;
    auto boolean(FormId form, std::string_view purpose) -> bool;
    auto bounded_integer(FormId form, std::string_view purpose) -> int;
    auto number(FormId form, std::string_view purpose) -> double;
    auto spelling(ValueId id) const -> std::string;
  private:
    auto collect(FormId form, EvaluationScope const& scope) -> ValueId;
    auto materialize(FormId form, ValueId value) -> FormId;
    auto append(ValueKind kind, FormId origin, std::size_t index) -> ValueId;
    auto expand(FormId form, unsigned depth, EvaluationScope const& scope) -> FormId;
    [[noreturn]] void fail(FormId form, std::string_view message) const;
    Syntax& syntax_;
    unsigned macro_depth_{};
    std::vector<FileBinding> definitions_;
    std::map<BindingId, MacroDefinition> macros_;
    std::vector<std::map<StringId, BindingId>> scopes_;
    std::array<std::vector<FormId>, static_cast<std::size_t>(ValueKind::syntax) + 1> origins_;
    std::vector<SignedMagnitude> integers_;
    std::vector<float> singles_;
    std::vector<double> floats_;
    std::vector<std::uint8_t> booleans_;
    std::vector<StringId> strings_;
    std::vector<FormId> forms_;
};
}
