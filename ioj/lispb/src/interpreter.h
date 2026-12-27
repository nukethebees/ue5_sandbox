#pragma once

#include "cpp_requests.h"
#include "s7_exports.h"

#include <lispb/error_or.h>
#include <lispb/expr_id.h>
#include <lispb/exprs.h>
#include <lispb/form_id.h>
#include <lispb/indices.h>
#include <lispb/initializer.h>
#include <lispb/integer_scalars.h>
#include <lispb/language_keyword.h>
#include <lispb/signed_magnitude.h>
#include <lispb/syntax_indices.h>
#include <lispb/type_graph.h>
#include <lispb/type_id.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace lispb {
struct ModuleSymbolId;
class ModuleLookups;

class Interpreter {
  public:
    Interpreter(Diagnostics& diagnostics,
                Strings& strings,
                Tokens const& tokens,
                Forms const& forms,
                ModuleLookups const& module_lookups);

    auto run(std::span<FormSpan const> root_form_spans) -> DiagnosticId;
    auto eval(FormId form, std::optional<TypeId> declared_type = {}) -> ErrorOr<ExprId>;

    Exprs exprs{};
    TypeGraph graph;
    cpp::Requests requests;
    S7Exports exports;

  private:
    enum class DefinitionState : std::uint8_t { pending, resolving, resolved };
    enum class Edges { tables, aggregate };
    enum class TypeUse { operand, export_target };

    struct Definition {
        DefinitionState state{};
        ExprId value{};
    };

    struct ModuleValues {
        std::vector<Definition> definitions;
        std::vector<std::optional<TypeId>> declaration_types;
    };

    auto resolve(ModuleSymbolId id) -> ErrorOr<ExprId>;
    auto integer(FormId form, std::string_view purpose) -> ErrorOr<SignedMagnitude>;
    auto spelling(ExprId id) const -> std::string;
    auto boolean(FormId form, std::string_view purpose) -> ErrorOr<bool>;
    auto bounded_integer(FormId form, std::string_view purpose) -> ErrorOr<int>;

    auto operands(FormId form, LanguageKeyword kind, std::size_t required)
        -> ErrorOr<std::span<FormId const>>;
    auto keyword(FormId form, std::string_view purpose, bool (*allowed)(LanguageKeyword) noexcept)
        -> ErrorOr<LanguageKeyword>;
    auto enum_helpers(FormId list) -> ErrorOr<std::vector<LanguageKeyword>>;
    auto width(FormId form, std::string_view purpose) -> ErrorOr<BitWidth>;
    auto string_list(FormId form, LanguageKeyword key) -> ErrorOr<std::vector<StringId>>;
    auto named_type(FormId form, TypeUse use = TypeUse::operand) -> ErrorOr<TypeId>;

    auto analyze_initializer(FormId form) -> ErrorOr<Initializer>;
    auto analyze_column(FormId form) -> DiagnosticId;
    auto analyze_soa(TypeId id, FormId form) -> DiagnosticId;
    auto analyze_enumerator(TypeId owner, FormId form, std::size_t start) -> DiagnosticId;
    auto analyze_enum_array(FormId form) -> DiagnosticId;
    auto analyze_enum(TypeId id, FormId form, TypeId owner, std::size_t start) -> DiagnosticId;
    auto analyze_record_member(TypeId owner, FormId form, bool packed) -> DiagnosticId;
    auto analyze_record(TypeId id, FormId form, bool packed) -> DiagnosticId;
    auto tag_name(FormId form) -> ErrorOr<StringId>;
    auto analyze_tagged_union(TypeId id, FormId form) -> DiagnosticId;
    auto analyze_integer_code(FormId form) -> ErrorOr<NamedCode>;
    auto analyze_integer_scalar(TypeId type, FormId form) -> DiagnosticId;
    auto analyze_floating_point(FormId form) -> DiagnosticId;

    auto resolve_enum(TypeId id, TypeId owner, std::optional<std::uint8_t> requested_width)
        -> DiagnosticId;
    auto resolve_initializer(TypeId record, std::uint32_t member) -> DiagnosticId;
    auto resolve_record(TypeId record) -> DiagnosticId;
    auto analyze_constructor(TypeId record, FormId constructor) -> DiagnosticId;
    auto validate_enum_array(TypeId array) -> DiagnosticId;
    auto resolve_definition(TypeId type) -> DiagnosticId;
    auto check_cycles(Edges edges) -> DiagnosticId;
    auto resolve_table(TypeId type) -> DiagnosticId;
    auto resolve_width(TypeId type) -> DiagnosticId;
    auto aggregate_edges(TypeId type, auto visit) const -> DiagnosticId;

    auto cpp_lines(FormId value, LanguageKeyword key) -> ErrorOr<std::vector<StringId>>;
    auto analyze_namespace(FormId form, StringId header_path) -> ErrorOr<StringId>;
    auto claim_cpp_export(FormId form) -> ErrorOr<TypeId>;
    auto analyze_map(FormId form) -> DiagnosticId;
    auto analyze_header(FormId form) -> DiagnosticId;
    auto analyze_post(FormId form) -> DiagnosticId;
    auto validate_enum_array_keys(TypeId enumeration) -> DiagnosticId;
    auto bind_s7_field(FormId form, std::size_t start) -> DiagnosticId;
    auto bind_s7_type(FormId form) -> DiagnosticId;
    auto analyze_s7(FormId form) -> DiagnosticId;

    Diagnostics& diagnostics_;
    Strings& strings_;
    Tokens const& tokens_;
    Forms const& forms_;
    ModuleLookups const& module_lookups_;

    std::vector<ModuleValues> module_values_;
    ModuleId module_{};
    std::set<TypeId> assigned_;
};
}
