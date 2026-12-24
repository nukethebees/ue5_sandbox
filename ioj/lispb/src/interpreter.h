#pragma once

#include "cpp_requests.h"
#include "s7_export.h"

#include <lispb/error_or.h>
#include <lispb/expr_id.h>
#include <lispb/exprs.h>
#include <lispb/form_id.h>
#include <lispb/indices.h>
#include <lispb/signed_magnitude.h>
#include <lispb/syntax_indices.h>
#include <lispb/type_graph.h>
#include <lispb/type_id.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace lispb {
class ModuleLookups;
struct SemanticAnalyzer;

class Interpreter {
  public:
    enum class TypeUse { operand, export_target };

    Interpreter(Diagnostics& diagnostics,
                Tokens const& tokens,
                Forms const& forms,
                ModuleLookups const& module_lookups);

    auto run(std::span<FormSpan const> root_form_spans) -> DiagnosticId;
    auto named_type(ModuleId module, FormId form, TypeUse use = TypeUse::operand) const
        -> ErrorOr<TypeId>;
    auto eval(FormId form,
              SemanticAnalyzer* analyzer = nullptr,
              std::optional<TypeId> declared_type = {}) -> ErrorOr<ExprId>;

    auto integer(FormId form, std::string_view purpose) -> ErrorOr<SignedMagnitude>;
    auto boolean(FormId form, std::string_view purpose) -> ErrorOr<bool>;
    auto bounded_integer(FormId form, std::string_view purpose) -> ErrorOr<int>;

    Exprs exprs{};
    TypeGraph graph;
    cpp::Requests requests;
    S7Exports exports;

  private:
    friend struct SemanticAnalyzer;

    enum class DefinitionState : std::uint8_t { pending, resolving, resolved };

    struct Definition {
        DefinitionState state{};
        ExprId value{};
    };

    auto resolve(std::size_t row) -> ErrorOr<ExprId>;
    auto spelling(ExprId id) const -> std::string;

    Diagnostics& diagnostics_;
    Tokens const& tokens_;
    Forms const& forms_;
    ModuleLookups const& module_lookups_;

    std::vector<Definition> definitions_;
    std::vector<std::optional<TypeId>> declaration_types_;
};
}
