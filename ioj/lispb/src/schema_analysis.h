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
#include <string>
#include <string_view>
#include <vector>

namespace lispb {
class Evaluator;

class Declarations;
class RegisteredTypes;
struct TypeRegistry;
struct TypeBinding;
struct ModuleHandle;
struct ExternalScalarId;

auto classify_declaration(Diagnostics& diagnostics,
                          Sources const& sources,
                          Tokens const& tokens,
                          Forms const& forms,
                          FormId form) -> ErrorOr<ClassifiedForm>;
struct SchemaAnalyzer {
    Diagnostics& diagnostics;
    Sources& sources;
    Tokens& tokens;
    Forms& forms;
    Evaluator& evaluator;
    Declarations& declarations;

    auto analyze_module(MacroExpansions& expansions, ClassifiedForm item) -> ErrorOr<ModuleHandle>;
    auto register_type(MacroExpansions& expansions, ClassifiedForm item, TypeRegistry& registry)
        -> DiagnosticId;
    auto analyze_type_definition(MacroExpansions& expansions, FormId form, TypeRegistry& registry)
        -> ErrorOr<TypeBinding>;
  private:
    auto identifier(FormId form, std::string_view purpose) -> ErrorOr<StringId>;
    auto keyword(FormId form, std::string_view purpose, Fields::Predicate allowed)
        -> ErrorOr<LanguageKeyword>;
    auto keywords(Fields const& fields, LanguageKeyword key, Fields::Predicate allowed)
        -> ErrorOr<SchemaRange<LanguageKeyword>>;
    auto width(MacroExpansions& expansions, FormId form, std::string_view purpose)
        -> ErrorOr<BitWidth>;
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
    auto unsigned_integer(MacroExpansions& expansions, FormId form, std::string_view purpose)
        -> ErrorOr<std::uint64_t>;
    auto cpp_lines_or(Fields const& fields, LanguageKeyword key) -> ErrorOr<std::vector<StringId>>;
    auto boolean_or(MacroExpansions& expansions,
                    Fields const& fields,
                    LanguageKeyword key,
                    bool fallback = false) -> ErrorOr<bool>;
    auto analyze_type_ref(FormId form) -> ErrorOr<TypeRefId>;
    auto analyze_initializer(MacroExpansions& expansions,
                             Fields const& fields,
                             LanguageKeyword context) -> ErrorOr<std::optional<SchemaInitializer>>;
    auto analyze_parameter(MacroExpansions& expansions, FormId form) -> ErrorOr<ParameterId>;
    auto analyze_function(MacroExpansions& expansions,
                          FormId form,
                          LanguageKeyword head,
                          bool soa_owner = false,
                          std::optional<LanguageKeyword> access = {}) -> ErrorOr<FunctionSchemaId>;
    auto analyze_column(MacroExpansions& expansions, FormId form) -> ErrorOr<SoaMemberId>;
    auto analyze_soa(MacroExpansions& expansions, FormId form) -> ErrorOr<DeclarationHandle>;
    auto analyze_module_settings(Fields const& fields) -> ErrorOr<ModuleSettingsId>;
    auto analyze_relation(FormId form) -> ErrorOr<SemanticRelationId>;
    auto analyze_projections(MacroExpansions& expansions,
                             Fields const& owner,
                             DeclarationHandle declaration) -> ErrorOr<bool>;
    auto analyze_enum_array(MacroExpansions& expansions, FormId form) -> ErrorOr<DeclarationHandle>;
    auto analyze_enum(MacroExpansions& expansions,
                      FormId form,
                      LanguageKeyword head,
                      std::vector<EnumeratorId> values = {}) -> ErrorOr<DeclarationHandle>;
    auto analyze_enumerator(MacroExpansions& expansions, Fields const& value)
        -> ErrorOr<EnumeratorId>;
    auto analyze_facade_target_storage(FormId form) -> ErrorOr<bool>;
    auto analyze_facade_access(Fields const& fields, LanguageKeyword key, LanguageKeyword fallback)
        -> ErrorOr<LanguageKeyword>;
    auto analyze_facade_friend_kind(Fields const& fields) -> ErrorOr<LanguageKeyword>;
    auto analyze_facade(MacroExpansions& expansions, FormId form) -> ErrorOr<DeclarationHandle>;
    auto analyze_control(MacroExpansions& expansions, FormId form) -> ErrorOr<SettingControlId>;
    auto analyze_setting(MacroExpansions& expansions, FormId form) -> ErrorOr<SettingId>;
    auto
        analyze_record_member(MacroExpansions& expansions, FormId form, bool packed, bool projected)
            -> ErrorOr<ChildOccurrenceId>;
    auto analyze_record(MacroExpansions& expansions, FormId form, LanguageKeyword kind)
        -> ErrorOr<DeclarationHandle>;
    auto analyze_tagged_union(MacroExpansions& expansions, FormId form)
        -> ErrorOr<DeclarationHandle>;
    auto analyze_integer_scalar(MacroExpansions& expansions, FormId form)
        -> ErrorOr<DeclarationHandle>;
    auto analyze_normal_declaration(MacroExpansions& expansions, ClassifiedForm item)
        -> ErrorOr<DeclarationHandle>;
    auto read_integer_domain(MacroExpansions& expansions,
                             FormId form,
                             Fields const& fields,
                             bool external) -> ErrorOr<IntegerDomainId>;
};

}
