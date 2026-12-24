#pragma once
#include "cpp_requests.h"

#include <lispb/error_or.h>
#include <lispb/fields.h>
#include <lispb/forms.h>
#include <lispb/indices.h>
#include <lispb/initializer.h>
#include <lispb/language_keyword.h>
#include <lispb/packed_integer_value.h>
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
class Exprs;
class Interpreter;
class ModuleLookups;
struct S7Exports;

struct SemanticAnalyzer {
    SemanticAnalyzer(Diagnostics& diagnostics,
                     Sources const& sources,
                     Tokens const& tokens,
                     Forms const& forms,
                     ModuleLookups const& module_lookups,
                     Interpreter& interpreter,
                     TypeGraph& graph,
                     cpp::Requests& requests)
        : diagnostics_{diagnostics}
        , sources_{sources}
        , tokens_{tokens}
        , forms_{forms}
        , module_lookups_{module_lookups}
        , interpreter_{interpreter}
        , graph_{graph}
        , requests_{requests} {}

    auto bind_definitions(std::span<FormSpan const> root_form_spans, ModuleLookups& bindings)
        -> DiagnosticId;
    auto bind_module(ModuleId owner_module,
                     std::span<FormId const> expanded_ids,
                     ModuleLookups& bindings) -> DiagnosticId;
    auto analyze(std::span<FormSpan const> root_form_spans, S7Exports& exports, Exprs& exprs)
        -> DiagnosticId;

  private:
    enum class Edges { tables, aggregate };
    auto resolve_record(TypeId record) -> DiagnosticId;
    auto analyze_constructor(TypeId record, FormId constructor) -> DiagnosticId;
    auto finalize() -> DiagnosticId;
    auto str(StringId id) const -> std::string;
    auto declaration_name(TypeId id) const -> std::string;
    auto validate_enum_array(TypeId array) -> DiagnosticId;
    auto validate_enum_array_keys(TypeId enumeration) -> DiagnosticId;
    auto resolve_definition(TypeId type) -> DiagnosticId;
    auto check_cycles(Edges edges) -> DiagnosticId;
    auto resolve_table(TypeId type) -> DiagnosticId;
    auto resolve_width(TypeId type) -> DiagnosticId;
    auto aggregate_edges(TypeId type, auto visit) const -> DiagnosticId;

    enum class TypeUse { operand, export_target };
    auto named_type(FormId form, TypeUse use = TypeUse::operand) -> ErrorOr<TypeId>;
    auto claim_cpp_export(FormId form) -> ErrorOr<TypeId>;
    auto analyze_map(ClassifiedForm item) -> DiagnosticId;
    auto analyze_header(ClassifiedForm item) -> ErrorOr<cpp::HeaderRequest>;

    auto keyword(FormId form, std::string_view purpose, Fields::Predicate allowed)
        -> ErrorOr<LanguageKeyword>;
    auto keywords(Fields const& fields, LanguageKeyword key, Fields::Predicate allowed)
        -> ErrorOr<std::vector<LanguageKeyword>>;
    auto width(FormId form, std::string_view purpose) -> ErrorOr<BitWidth>;
    auto text_id(FormId form, std::string_view purpose) -> ErrorOr<StringId>;
    auto symbol(FormId form, std::string_view purpose) -> ErrorOr<StringId>;

    using StringReader = decltype(&SemanticAnalyzer::text_id);
    auto read_fields(ClassifiedForm item,
                     std::size_t positionals,
                     Fields::Predicate properties = nullptr,
                     Fields::Predicate children = nullptr) -> ErrorOr<Fields>;
    auto optional_string(Fields const& fields,
                         LanguageKeyword key,
                         StringReader read = &SemanticAnalyzer::text_id)
        -> ErrorOr<std::optional<StringId>>;
    auto string_list(FormId form, std::string_view purpose, StringReader read)
        -> ErrorOr<std::vector<StringId>>;
    auto optional_list(Fields const& fields,
                       LanguageKeyword key,
                       StringReader read = &SemanticAnalyzer::text_id)
        -> ErrorOr<std::vector<StringId>>;
    auto unsigned_integer(FormId form, std::string_view purpose) -> ErrorOr<std::uint64_t>;
    auto cpp_lines_or(Fields const& fields, LanguageKeyword key) -> ErrorOr<std::vector<StringId>>;
    auto boolean_or(Fields const& fields, LanguageKeyword key, bool fallback = false)
        -> ErrorOr<bool>;

    auto resolve_initializer(TypeId record, std::uint32_t member) -> DiagnosticId;
    auto analyze_initializer(Fields const& fields) -> ErrorOr<Initializer>;

    auto analyze_column(ClassifiedForm item) -> DiagnosticId;
    auto analyze_soa(TypeId id, ClassifiedForm item) -> DiagnosticId;
    auto analyze_namespace(FormId form, StringId header_path) -> ErrorOr<StringId>;
    auto analyze_header_options(Fields const& fields) -> ErrorOr<cpp::FileOptions>;
    auto analyze_s7(ClassifiedForm item, S7Exports& exports) -> DiagnosticId;
    auto bind_s7_type(FormId form, S7Exports& exports) -> DiagnosticId;
    auto bind_s7_field(ClassifiedForm item, S7Exports& exports, std::size_t start) -> DiagnosticId;

    auto analyze_enum_array(ClassifiedForm item) -> DiagnosticId;
    auto analyze_enum(TypeId id, ClassifiedForm item, TypeId owner, std::size_t start)
        -> DiagnosticId;
    auto resolve_enum(TypeId id, TypeId owner, std::optional<std::uint8_t> requested_width)
        -> DiagnosticId;
    auto analyze_enumerator(TypeId owner, Fields const& value, std::size_t start) -> DiagnosticId;

    auto analyze_record_member(TypeId owner, ClassifiedForm item, bool packed) -> DiagnosticId;
    auto analyze_record(TypeId id, ClassifiedForm item) -> DiagnosticId;
    auto analyze_tagged_union(TypeId id, ClassifiedForm item) -> DiagnosticId;
    auto analyze_integer_scalar(TypeId id, ClassifiedForm item) -> DiagnosticId;
    auto analyze_declaration(TypeId type, ClassifiedForm item) -> DiagnosticId;
    auto read_integer_domain(FormId form, Fields const& fields, TypeId type) -> DiagnosticId;

    Diagnostics& diagnostics_;
    Sources const& sources_;
    Tokens const& tokens_;
    Forms const& forms_;
    ModuleLookups const& module_lookups_;
    Interpreter& interpreter_;
    TypeGraph& graph_;
    cpp::Requests& requests_;

    ModuleId module_{};
    std::set<TypeId> assigned_;
};

}
