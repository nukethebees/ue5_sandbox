#pragma once
#include <lispb/error_or.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/schema/bit_width.h>
#include <lispb/schema/declarations/declaration_handle.h>
#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/declarations/packed_integer_value.h>
#include <lispb/schema/declarations/schema_initializer.h>
#include <lispb/schema/declarations/schema_range.h>
#include <lispb/syntax/fields.h>
#include <lispb/syntax/forms.h>
#include <lispb/syntax/indices.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace lispb {
class Evaluator;

class Declarations;
struct Manifest;
struct ModuleHandle;

struct SchemaAnalyzer {
    Diagnostics& diagnostics;
    Sources const& sources;
    Tokens const& tokens;
    Forms const& forms;
    Evaluator& evaluator;
    Declarations& declarations;

    SourceFileId file{};
    std::vector<BindingId> definitions;

    struct Output {
        SourceFileId source;
        ClassifiedForm item;
    };

    std::vector<Output> outputs;

    auto bind_file(SourceFileId source, std::span<FormId const> expanded) -> DiagnosticId;
    auto analyze(Manifest& manifest) -> DiagnosticId;

    std::set<BindingId> assigned;

  private:
    auto dependencies(Fields const& fields, LanguageKeyword key) -> ErrorOr<SchemaRange<BindingId>>;

    auto export_binding(FormId form) -> ErrorOr<BindingId>;
    auto analyze_map(FormId form) -> DiagnosticId;
    auto analyze_external(FormId form, BindingId id) -> DiagnosticId;
    auto analyze_header(FormId form) -> ErrorOr<ModuleHandle>;
    auto analyze_settings_module(ClassifiedForm item) -> ErrorOr<ModuleHandle>;

    auto identifier(FormId form, std::string_view purpose) -> ErrorOr<StringId>;
    auto keyword(FormId form, std::string_view purpose, Fields::Predicate allowed)
        -> ErrorOr<LanguageKeyword>;
    auto keywords(Fields const& fields, LanguageKeyword key, Fields::Predicate allowed)
        -> ErrorOr<SchemaRange<LanguageKeyword>>;
    auto width(FormId form, std::string_view purpose) -> ErrorOr<BitWidth>;
    auto optional_type(Fields const& fields, LanguageKeyword key)
        -> ErrorOr<std::optional<TypeRefId>>;
    auto text_id(FormId form, std::string_view purpose) -> ErrorOr<StringId>;
    auto symbol(FormId form, std::string_view purpose) -> ErrorOr<StringId>;

    using StringReader = decltype(&SchemaAnalyzer::text_id);
    auto read_fields(FormId form,
                     LanguageKeyword head,
                     std::size_t positionals,
                     Fields::Predicate properties = nullptr,
                     Fields::Predicate children = nullptr,
                     bool allow_references = false) -> ErrorOr<Fields>;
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

    auto analyze_type_ref(FormId form) -> ErrorOr<TypeRefId>;
    auto analyze_initializer(Fields const& fields, LanguageKeyword context)
        -> ErrorOr<std::optional<SchemaInitializer>>;
    auto analyze_parameter(FormId form) -> ErrorOr<ParameterId>;
    auto analyze_function(FormId form,
                          LanguageKeyword head,
                          bool soa_owner = false,
                          std::optional<LanguageKeyword> access = {}) -> ErrorOr<FunctionSchemaId>;

    auto analyze_column(FormId form) -> ErrorOr<SoaMemberId>;
    auto analyze_soa(FormId form) -> ErrorOr<DeclarationHandle>;
    auto analyze_module_settings(Fields const& fields, bool header = false)
        -> ErrorOr<ModuleSettingsId>;
    auto analyze_relation(FormId form) -> ErrorOr<SemanticRelationId>;
    auto analyze_projections(Fields const& owner, DeclarationHandle declaration) -> DiagnosticId;

    auto analyze_enum_array(FormId form) -> ErrorOr<DeclarationHandle>;
    auto analyze_enum(FormId form, LanguageKeyword head, std::vector<EnumeratorId> values = {})
        -> ErrorOr<DeclarationHandle>;
    auto analyze_enumerator(Fields const& value) -> ErrorOr<EnumeratorId>;

    auto analyze_facade_target_storage(FormId form) -> ErrorOr<bool>;
    auto analyze_facade_access(Fields const& fields, LanguageKeyword key, LanguageKeyword fallback)
        -> ErrorOr<LanguageKeyword>;
    auto analyze_facade_friend_kind(Fields const& fields) -> ErrorOr<LanguageKeyword>;
    auto analyze_facade(FormId form) -> ErrorOr<DeclarationHandle>;

    auto analyze_control(FormId form) -> ErrorOr<SettingControlId>;
    auto analyze_setting(FormId form) -> ErrorOr<SettingId>;

    auto analyze_record_member(FormId form, bool packed, bool projected)
        -> ErrorOr<ChildOccurrenceId>;
    auto analyze_record(FormId form, LanguageKeyword kind) -> ErrorOr<DeclarationHandle>;
    auto analyze_tagged_union(FormId form) -> ErrorOr<DeclarationHandle>;
    auto analyze_integer_scalar(FormId form) -> ErrorOr<DeclarationHandle>;
    auto analyze_normal_declaration(ClassifiedForm item) -> ErrorOr<DeclarationHandle>;
    auto read_integer_domain(FormId form, Fields const& fields) -> ErrorOr<IntegerDomainId>;
};

}
