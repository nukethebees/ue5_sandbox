#pragma once

#include <lispb/error_or.h>
#include <lispb/file_bindings.h>
#include <lispb/indices.h>
#include <lispb/signed_magnitude.h>
#include <lispb/syntax_indices.h>
#include <lispb/value_id.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace lispb {
class Evaluator {
  public:
    Evaluator(Diagnostics& diagnostics,
              Tokens const& tokens,
              Forms const& forms,
              FileBindings bindings)
        : diagnostics_{diagnostics}
        , tokens_{tokens}
        , forms_{forms}
        , bindings_{std::move(bindings)} {}

    auto bindings() -> FileBindings& { return bindings_; }
    auto evaluate_definitions(std::span<FileBinding const> definitions) -> DiagnosticId;
    auto evaluate(FormId form) -> ErrorOr<ValueId>;

    auto origin(ValueId id) const -> FormId {
        if (id.kind() == ValueKind::Syntax) {
            return FormId{id.index()};
        }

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

    auto resolve(FileBinding const& binding) -> ErrorOr<ValueId>;
    auto append(ValueKind kind, FormId origin, std::size_t index) -> ValueId;

    Diagnostics& diagnostics_;
    Tokens const& tokens_;
    Forms const& forms_;
    FileBindings bindings_;
    std::vector<Definition> definitions_;

    std::array<std::vector<FormId>, static_cast<std::size_t>(ValueKind::Syntax)> origins_;
    std::vector<SignedMagnitude> integers_;
    std::vector<float> float32_values_;
    std::vector<double> float64_values_;
    std::vector<std::uint8_t> booleans_;
    std::vector<StringId> strings_;
};
}
