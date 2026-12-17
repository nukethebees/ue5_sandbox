#pragma once
#include <lispb/error_or.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/schema/declarations/declaration_handle.h>
#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/declarations/packed_integer_value.h>
#include <lispb/schema/declarations/schema_initializer.h>
#include <lispb/syntax/indices.h>

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace lispb {
class Fields;
class Evaluator;
}

namespace lispb {

class Declarations;
class RegisteredTypes;
struct TypeRegistry;
struct TypeBinding;
struct ModuleHandle;
struct ExternalScalarId;
namespace cpp {}
namespace cpp {}

struct ResolvedSettingsStorage {
    DeclarationHandle record;
    ModuleSettingsId owner;
};

class SchemaAnalyzer {
  public:
    auto analyze_module(Diagnostics& diagnostics,
                        Sources& sources,
                        Tokens& tokens,
                        Forms& forms,
                        Evaluator& evaluator,
                        Declarations& declarations,
                        lispb::FormId form) -> ErrorOr<ModuleHandle>;
    auto analyze_type_definition(Diagnostics& diagnostics,
                                 Sources& sources,
                                 Tokens& tokens,
                                 Forms& forms,
                                 Evaluator& evaluator,
                                 lispb::FormId form,
                                 TypeRegistry& registry) -> ErrorOr<TypeBinding>;
  private:
    auto optional_text_id(Diagnostics& diagnostics,
                          Sources const& sources,
                          Tokens const& tokens,
                          Forms const& forms,
                          lispb::Fields const& fields,
                          lispb::LanguageKeyword key) -> ErrorOr<std::optional<lispb::StringId>>;
    auto analyze_export_specifier(Diagnostics& diagnostics,
                                  Sources const& sources,
                                  Tokens const& tokens,
                                  Forms const& forms,
                                  lispb::Fields const& fields) -> ErrorOr<lispb::StringId>;
    auto optional_identifier(Diagnostics& diagnostics,
                             Sources const& sources,
                             Tokens const& tokens,
                             Forms const& forms,
                             lispb::Fields const& fields,
                             lispb::LanguageKeyword key) -> ErrorOr<std::optional<lispb::StringId>>;
    auto text_id_list(Diagnostics& diagnostics,
                      Sources const& sources,
                      Tokens const& tokens,
                      Forms const& forms,
                      lispb::FormId form,
                      std::string_view purpose) -> ErrorOr<std::vector<lispb::StringId>>;
    auto identifier_list(Diagnostics& diagnostics,
                         Sources const& sources,
                         Tokens const& tokens,
                         Forms const& forms,
                         lispb::FormId form,
                         std::string_view purpose) -> ErrorOr<std::vector<lispb::StringId>>;
    auto text_id_list_or(Diagnostics& diagnostics,
                         Sources const& sources,
                         Tokens const& tokens,
                         Forms const& forms,
                         lispb::Fields const& fields,
                         lispb::LanguageKeyword key) -> ErrorOr<std::vector<lispb::StringId>>;
    auto identifier_list_or(Diagnostics& diagnostics,
                            Sources const& sources,
                            Tokens const& tokens,
                            Forms const& forms,
                            lispb::Fields const& fields,
                            lispb::LanguageKeyword key) -> ErrorOr<std::vector<lispb::StringId>>;
    auto unsigned_integer(Diagnostics& diagnostics,
                          Sources& sources,
                          Tokens& tokens,
                          Forms& forms,
                          Evaluator& evaluator,
                          lispb::FormId form,
                          std::string_view purpose) -> ErrorOr<std::uint64_t>;
    auto packed_integer(Diagnostics& diagnostics,
                        Sources& sources,
                        Tokens& tokens,
                        Forms& forms,
                        Evaluator& evaluator,
                        lispb::FormId form,
                        std::string_view purpose) -> ErrorOr<PackedIntegerValue>;
    auto optional_text(Diagnostics& diagnostics,
                       Sources const& sources,
                       Tokens const& tokens,
                       Forms const& forms,
                       lispb::Fields const& fields,
                       lispb::LanguageKeyword key) -> ErrorOr<std::optional<std::string>>;
    auto cpp_lines_or(Diagnostics& diagnostics,
                      Sources const& sources,
                      Tokens const& tokens,
                      Forms const& forms,
                      lispb::Fields const& fields,
                      lispb::LanguageKeyword key) -> ErrorOr<std::vector<lispb::StringId>>;
    auto boolean_or(Diagnostics& diagnostics,
                    Sources& sources,
                    Tokens& tokens,
                    Forms& forms,
                    Evaluator& evaluator,
                    lispb::Fields const& fields,
                    lispb::LanguageKeyword key,
                    bool fallback = false) -> ErrorOr<bool>;
    auto analyze_type_ref(Diagnostics& diagnostics,
                          Sources const& sources,
                          Tokens const& tokens,
                          Forms const& forms,
                          Declarations& declarations,
                          lispb::FormId form) -> ErrorOr<TypeRefId>;
    auto analyze_initializer(Diagnostics& diagnostics,
                             Sources& sources,
                             Tokens& tokens,
                             Forms& forms,
                             Evaluator& evaluator,
                             Declarations& declarations,
                             lispb::Fields const& fields,
                             lispb::LanguageKeyword context)
        -> ErrorOr<std::optional<SchemaInitializer>>;
    auto analyze_parameter(Diagnostics& diagnostics,
                           Sources& sources,
                           Tokens& tokens,
                           Forms& forms,
                           Evaluator& evaluator,
                           Declarations& declarations,
                           lispb::FormId form) -> ErrorOr<ParameterId>;
    auto analyze_function(Diagnostics& diagnostics,
                          Sources& sources,
                          Tokens& tokens,
                          Forms& forms,
                          Evaluator& evaluator,
                          Declarations& declarations,
                          lispb::FormId form,
                          bool soa_owner = false) -> ErrorOr<FunctionSchemaId>;
    auto analyze_column(Diagnostics& diagnostics,
                        Sources& sources,
                        Tokens& tokens,
                        Forms& forms,
                        Evaluator& evaluator,
                        Declarations& declarations,
                        lispb::FormId form) -> ErrorOr<SoaMemberId>;
    auto analyze_soa(Diagnostics& diagnostics,
                     Sources& sources,
                     Tokens& tokens,
                     Forms& forms,
                     Evaluator& evaluator,
                     Declarations& declarations,
                     lispb::FormId form) -> ErrorOr<DeclarationHandle>;
    auto analyze_module_settings(Diagnostics& diagnostics,
                                 Sources const& sources,
                                 Tokens const& tokens,
                                 Forms const& forms,
                                 Declarations& declarations,
                                 lispb::Fields const& fields) -> ErrorOr<ModuleSettingsId>;
    auto analyze_relation(Diagnostics& diagnostics,
                          Sources const& sources,
                          Tokens const& tokens,
                          Forms const& forms,
                          Declarations& declarations,
                          lispb::FormId form) -> ErrorOr<SemanticRelationId>;
    auto analyze_projections(Diagnostics& diagnostics,
                             Sources& sources,
                             Tokens& tokens,
                             Forms& forms,
                             Evaluator& evaluator,
                             Declarations& declarations,
                             lispb::Fields const& owner,
                             DeclarationHandle declaration) -> ErrorOr<bool>;
    auto analyze_enum_array(Diagnostics& diagnostics,
                            Sources& sources,
                            Tokens& tokens,
                            Forms& forms,
                            Evaluator& evaluator,
                            Declarations& declarations,
                            lispb::FormId form) -> ErrorOr<DeclarationHandle>;
    auto analyze_enum(Diagnostics& diagnostics,
                      Sources& sources,
                      Tokens& tokens,
                      Forms& forms,
                      Evaluator& evaluator,
                      Declarations& declarations,
                      lispb::FormId form,
                      std::vector<EnumeratorId> values = {}) -> ErrorOr<DeclarationHandle>;
    auto analyze_enumerator(Diagnostics& diagnostics,
                            Sources& sources,
                            Tokens& tokens,
                            Forms& forms,
                            Evaluator& evaluator,
                            Declarations& declarations,
                            lispb::Fields const& value) -> ErrorOr<EnumeratorId>;
    auto analyze_facade_target_storage(Diagnostics& diagnostics,
                                       Sources const& sources,
                                       Tokens const& tokens,
                                       Forms const& forms,
                                       lispb::FormId form) -> ErrorOr<bool>;
    auto analyze_facade_access(Diagnostics& diagnostics,
                               Sources const& sources,
                               Tokens const& tokens,
                               Forms const& forms,
                               lispb::Fields const& fields,
                               lispb::LanguageKeyword key,
                               lispb::LanguageKeyword fallback) -> ErrorOr<lispb::LanguageKeyword>;
    auto analyze_facade_method(Diagnostics& diagnostics,
                               Sources& sources,
                               Tokens& tokens,
                               Forms& forms,
                               Evaluator& evaluator,
                               Declarations& declarations,
                               lispb::FormId form,
                               std::optional<lispb::LanguageKeyword> access = {})
        -> ErrorOr<FacadeMethodId>;
    auto analyze_facade_friend_kind(Diagnostics& diagnostics,
                                    Sources const& sources,
                                    Tokens const& tokens,
                                    Forms const& forms,
                                    lispb::Fields const& fields) -> ErrorOr<lispb::LanguageKeyword>;
    auto analyze_facade(Diagnostics& diagnostics,
                        Sources& sources,
                        Tokens& tokens,
                        Forms& forms,
                        Evaluator& evaluator,
                        Declarations& declarations,
                        lispb::FormId form) -> ErrorOr<DeclarationHandle>;
    auto analyze_control(Diagnostics& diagnostics,
                         Sources& sources,
                         Tokens& tokens,
                         Forms& forms,
                         Evaluator& evaluator,
                         Declarations& declarations,
                         lispb::FormId form) -> ErrorOr<SettingControlId>;
    auto resolve_settings_storage(Diagnostics& diagnostics,
                                  Sources const& sources,
                                  Tokens const& tokens,
                                  Forms const& forms,
                                  Declarations const& declarations,
                                  lispb::FormId form,
                                  StringId storage,
                                  std::optional<StringId> scope)
        -> ErrorOr<ResolvedSettingsStorage>;
    auto analyze_setting(Diagnostics& diagnostics,
                         Sources& sources,
                         Tokens& tokens,
                         Forms& forms,
                         Evaluator& evaluator,
                         Declarations& declarations,
                         lispb::FormId form,
                         DeclarationHandle storage,
                         std::optional<StringId> scope) -> ErrorOr<SettingId>;
    auto analyze_record_member(Diagnostics& diagnostics,
                               Sources& sources,
                               Tokens& tokens,
                               Forms& forms,
                               Evaluator& evaluator,
                               Declarations& declarations,
                               lispb::FormId form,
                               bool packed,
                               bool projected) -> ErrorOr<ChildOccurrenceId>;
    auto analyze_record(Diagnostics& diagnostics,
                        Sources& sources,
                        Tokens& tokens,
                        Forms& forms,
                        Evaluator& evaluator,
                        Declarations& declarations,
                        lispb::FormId form,
                        LanguageKeyword kind) -> ErrorOr<DeclarationHandle>;
    auto analyze_tagged_union(Diagnostics& diagnostics,
                              Sources& sources,
                              Tokens& tokens,
                              Forms& forms,
                              Evaluator& evaluator,
                              Declarations& declarations,
                              lispb::FormId form) -> ErrorOr<DeclarationHandle>;
    auto analyze_integer_scalar(Diagnostics& diagnostics,
                                Sources& sources,
                                Tokens& tokens,
                                Forms& forms,
                                Evaluator& evaluator,
                                Declarations& declarations,
                                lispb::FormId form) -> ErrorOr<DeclarationHandle>;
    auto analyze_normal_declaration(Diagnostics& diagnostics,
                                    Sources& sources,
                                    Tokens& tokens,
                                    Forms& forms,
                                    Evaluator& evaluator,
                                    Declarations& declarations,
                                    lispb::FormId form) -> ErrorOr<DeclarationHandle>;
    auto analyze_external_integer(Diagnostics& diagnostics,
                                  Sources& sources,
                                  Tokens& tokens,
                                  Forms& forms,
                                  Evaluator& evaluator,
                                  RegisteredTypes& registered,
                                  lispb::FormId form) -> ErrorOr<ExternalScalarId>;
};

}
