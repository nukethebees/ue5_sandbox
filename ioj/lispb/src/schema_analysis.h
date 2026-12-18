#pragma once
#include "cpp_requests.h"

#include <lispb/bit_width.h>
#include <lispb/declaration_indices.h>
#include <lispb/error_or.h>
#include <lispb/fields.h>
#include <lispb/forms.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/packed_integer_value.h>
#include <lispb/schema_indices.h>
#include <lispb/schema_initializer.h>
#include <lispb/schema_range.h>
#include <lispb/semantic_indices.h>
#include <lispb/semantic_model.h>
#include <lispb/syntax_indices.h>
#include <lispb/type_graph.h>

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace lispb {
class Evaluator;

struct AnalyzedSchema {
    TypeGraph types;
    SemanticModel semantics;
    cpp::Requests cpp;
    StringId constructors_path;
};

struct SchemaAnalyzer {
    Diagnostics& diagnostics;
    Sources const& sources;
    Tokens const& tokens;
    Forms const& forms;
    Evaluator& evaluator;

    SourceFileId file{};
    TypeGraph types;
    SemanticModel semantics;
    cpp::Requests requests;
    std::map<BindingId, TypeId> definitions;

    struct Output {
        SourceFileId source;
        ClassifiedForm item;
    };

    std::vector<Output> outputs;

    auto bind_file(SourceFileId source, std::span<FormId const> expanded) -> DiagnosticId;
    auto analyze() -> ErrorOr<AnalyzedSchema>;

    std::set<BindingId> assigned;

    enum class ConstructorMode : std::uint8_t { inferred, all, listed };

    struct ConstructorArgument {
        StringId name;
        SourceSpan span;
    };

    struct RecordConstructor {
        ConstructorMode mode{};
        std::vector<ConstructorArgument> arguments;
    };

    std::map<TypeId, RecordConstructor> constructors;
    std::map<ResolvedChildId, StringId> accessor_keys;
    struct PendingGroup {
        StringId name;
        std::vector<StringId> members;
    };
    std::map<TypeId, std::vector<PendingGroup>> pending_groups;
    std::map<FunctionId, std::vector<StringId>> append_columns;
    std::vector<TypeId> aggregate_order;
  private:
    auto register_type(LanguageKeyword kind) -> TypeId;
    enum class Edges { tables, aggregate };
    auto resolve_record(TypeId record) -> DiagnosticId;
    auto resolve_record_arguments(TypeId record) -> DiagnosticId;
    auto resolve_soa_body(TypeId schema, FunctionId function) -> DiagnosticId;
    auto finalize() -> DiagnosticId;
    auto str(StringId id) const -> std::string;
    auto declaration_name(TypeId id) const -> std::string;
    auto validate_enum_array(TypeId array) -> DiagnosticId;
    auto validate_tagged_union(TypeId owner) -> DiagnosticId;
    auto validate_integer_scalar(lispb::TypeId const& scalar) -> DiagnosticId;
    auto relationship(std::optional<SemanticRelationId> source, std::string_view ctx)
        -> DiagnosticId;
    auto enum_array_field_names(TypeId enumeration) -> ErrorOr<std::vector<StringId>>;
    auto resolve_definition(TypeId type) -> DiagnosticId;
    auto resolve_settings() -> DiagnosticId;
    auto check_cycles(Edges edges) -> DiagnosticId;
    auto resolve_table(TypeId type, auto follow) -> DiagnosticId;
    auto aggregate_edges(TypeId type, auto visit) const -> DiagnosticId;
    auto dependencies(Fields const& fields, LanguageKeyword key) -> ErrorOr<std::vector<TypeId>>;

    auto export_binding(FormId form) -> ErrorOr<TypeId>;
    auto analyze_map(FormId form) -> DiagnosticId;
    auto analyze_external(FormId form, TypeId id) -> DiagnosticId;
    auto analyze_header(FormId form) -> ErrorOr<cpp::HeaderRequest>;
    auto analyze_settings_module(ClassifiedForm item) -> ErrorOr<cpp::SettingsRequest>;

    auto keyword(FormId form, std::string_view purpose, Fields::Predicate allowed)
        -> ErrorOr<LanguageKeyword>;
    auto keywords(Fields const& fields, LanguageKeyword key, Fields::Predicate allowed)
        -> ErrorOr<std::vector<LanguageKeyword>>;
    auto width(FormId form, std::string_view purpose) -> ErrorOr<BitWidth>;
    auto optional_type(Fields const& fields, LanguageKeyword key) -> ErrorOr<TypeExpression>;
    auto text_id(FormId form, std::string_view purpose) -> ErrorOr<StringId>;
    auto symbol(FormId form, std::string_view purpose) -> ErrorOr<StringId>;

    using StringReader = decltype(&SchemaAnalyzer::text_id);
    auto read_fields(FormId form,
                     LanguageKeyword head,
                     std::size_t positionals,
                     Fields::Predicate properties = nullptr,
                     Fields::Predicate children = nullptr) -> ErrorOr<Fields>;
    auto optional_string(Fields const& fields,
                         LanguageKeyword key,
                         StringReader read = &SchemaAnalyzer::text_id)
        -> ErrorOr<std::optional<StringId>>;
    auto analyze_export_specifier(Fields const& fields) -> ErrorOr<StringId>;
    auto string_list(FormId form, std::string_view purpose, StringReader read)
        -> ErrorOr<std::vector<StringId>>;
    auto optional_list(Fields const& fields,
                       LanguageKeyword key,
                       StringReader read = &SchemaAnalyzer::text_id)
        -> ErrorOr<std::vector<StringId>>;
    auto unsigned_integer(FormId form, std::string_view purpose) -> ErrorOr<std::uint64_t>;
    auto cpp_lines_or(Fields const& fields, LanguageKeyword key) -> ErrorOr<std::vector<StringId>>;
    auto boolean_or(Fields const& fields, LanguageKeyword key, bool fallback = false)
        -> ErrorOr<bool>;

    auto analyze_type_expression(FormId form) -> ErrorOr<TypeExpression>;
    auto analyze_initializer(Fields const& fields, LanguageKeyword context)
        -> ErrorOr<std::optional<SchemaInitializer>>;
    auto analyze_parameter(FormId form) -> ErrorOr<ParameterId>;
    auto analyze_function(FormId form,
                          LanguageKeyword head,
                          bool soa_owner = false,
                          std::optional<LanguageKeyword> access = {}) -> ErrorOr<FunctionId>;

    auto analyze_column(FormId form) -> ErrorOr<SoaColumnId>;
    auto analyze_soa(TypeId id, FormId form) -> DiagnosticId;
    auto analyze_namespace(FormId form, StringId module) -> ErrorOr<StringId>;
    auto analyze_module_settings(Fields const& fields, bool header = false)
        -> ErrorOr<cpp::FileOptions>;
    auto analyze_relation(FormId form) -> ErrorOr<SemanticRelationId>;
    auto analyze_projections(Fields const& owner, TypeId declaration) -> DiagnosticId;

    auto analyze_enum_array(TypeId id, FormId form) -> DiagnosticId;
    auto analyze_enum(TypeId id,
                      FormId form,
                      LanguageKeyword head,
                      std::vector<EnumeratorId> values = {}) -> DiagnosticId;
    auto resolve_enum(TypeId id,
                      std::optional<StringId> count_name = {},
                      std::span<StringId const> contiguous_groups = {}) -> DiagnosticId;
    auto analyze_enumerator(Fields const& value) -> ErrorOr<EnumeratorId>;

    auto analyze_facade_target_storage(FormId form) -> ErrorOr<bool>;
    auto analyze_facade_access(Fields const& fields, LanguageKeyword key, LanguageKeyword fallback)
        -> ErrorOr<LanguageKeyword>;
    auto analyze_facade_friend_kind(Fields const& fields) -> ErrorOr<LanguageKeyword>;
    auto analyze_facade(TypeId id, FormId form) -> DiagnosticId;

    auto analyze_control(FormId form) -> ErrorOr<SettingControlId>;
    auto analyze_setting(FormId form) -> ErrorOr<SettingId>;

    auto analyze_record_member(FormId form, bool packed, bool projected)
        -> ErrorOr<ResolvedChildId>;
    auto analyze_record(TypeId id, FormId form, LanguageKeyword kind) -> DiagnosticId;
    auto analyze_tagged_union(TypeId id, FormId form) -> DiagnosticId;
    auto analyze_integer_scalar(TypeId id, FormId form) -> DiagnosticId;
    auto analyze_normal_declaration(TypeId type, ClassifiedForm item) -> DiagnosticId;
    auto read_integer_domain(FormId form, Fields const& fields, TypeId type) -> DiagnosticId;
};

}
