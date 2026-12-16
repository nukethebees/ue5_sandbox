#pragma once
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/schema/declarations/cpp_projection.h>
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
    auto analyze_module(Sources& sources,
                        Tokens& tokens,
                        Forms& forms,
                        Evaluator& evaluator,
                        Declarations& declarations,
                        lispb::FormId form) -> ModuleHandle;
    auto analyze_type_definition(Sources& sources,
                                 Tokens& tokens,
                                 Forms& forms,
                                 Evaluator& evaluator,
                                 lispb::FormId form,
                                 TypeRegistry& registry) -> TypeBinding;
  private:
    auto optional_text_id(Sources const& sources,
                          Tokens const& tokens,
                          Forms const& forms,
                          lispb::Fields const& fields,
                          lispb::LanguageKeyword key) -> std::optional<lispb::StringId>;
    auto analyze_export_specifier(Sources const& sources,
                                  Tokens const& tokens,
                                  Forms const& forms,
                                  lispb::Fields const& fields) -> lispb::StringId;
    auto optional_identifier(Sources const& sources,
                             Tokens const& tokens,
                             Forms const& forms,
                             lispb::Fields const& fields,
                             lispb::LanguageKeyword key) -> std::optional<lispb::StringId>;
    auto text_id_list(Sources const& sources,
                      Tokens const& tokens,
                      Forms const& forms,
                      lispb::FormId form,
                      std::string_view purpose) -> std::vector<lispb::StringId>;
    auto identifier_list(Sources const& sources,
                         Tokens const& tokens,
                         Forms const& forms,
                         lispb::FormId form,
                         std::string_view purpose) -> std::vector<lispb::StringId>;
    auto text_id_list_or(Sources const& sources,
                         Tokens const& tokens,
                         Forms const& forms,
                         lispb::Fields const& fields,
                         lispb::LanguageKeyword key) -> std::vector<lispb::StringId>;
    auto identifier_list_or(Sources const& sources,
                            Tokens const& tokens,
                            Forms const& forms,
                            lispb::Fields const& fields,
                            lispb::LanguageKeyword key) -> std::vector<lispb::StringId>;
    auto unsigned_integer(Sources& sources,
                          Tokens& tokens,
                          Forms& forms,
                          Evaluator& evaluator,
                          lispb::FormId form,
                          std::string_view purpose) -> std::uint64_t;
    auto packed_integer(Sources& sources,
                        Tokens& tokens,
                        Forms& forms,
                        Evaluator& evaluator,
                        lispb::FormId form,
                        std::string_view purpose) -> PackedIntegerValue;
    auto optional_text(Sources const& sources,
                       Tokens const& tokens,
                       Forms const& forms,
                       lispb::Fields const& fields,
                       lispb::LanguageKeyword key) -> std::optional<std::string>;
    auto cpp_lines_or(Sources const& sources,
                      Tokens const& tokens,
                      Forms const& forms,
                      lispb::Fields const& fields,
                      lispb::LanguageKeyword key) -> std::vector<lispb::StringId>;
    auto boolean_or(Sources& sources,
                    Tokens& tokens,
                    Forms& forms,
                    Evaluator& evaluator,
                    lispb::Fields const& fields,
                    lispb::LanguageKeyword key,
                    bool fallback = false) -> bool;
    auto analyze_type_ref(Sources const& sources,
                          Tokens const& tokens,
                          Forms const& forms,
                          Declarations& declarations,
                          lispb::FormId form) -> TypeRefId;
    auto analyze_initializer(Sources& sources,
                             Tokens& tokens,
                             Forms& forms,
                             Evaluator& evaluator,
                             Declarations& declarations,
                             lispb::Fields const& fields,
                             lispb::LanguageKeyword context) -> std::optional<SchemaInitializer>;
    auto analyze_parameter(Sources& sources,
                           Tokens& tokens,
                           Forms& forms,
                           Evaluator& evaluator,
                           Declarations& declarations,
                           lispb::FormId form) -> ParameterId;
    auto analyze_function(Sources& sources,
                          Tokens& tokens,
                          Forms& forms,
                          Evaluator& evaluator,
                          Declarations& declarations,
                          lispb::FormId form,
                          bool soa_owner = false) -> FunctionSchemaId;
    auto analyze_member(Sources& sources,
                        Tokens& tokens,
                        Forms& forms,
                        Evaluator& evaluator,
                        Declarations& declarations,
                        lispb::FormId form) -> SoaMemberId;
    auto analyze_soa(Sources& sources,
                     Tokens& tokens,
                     Forms& forms,
                     Evaluator& evaluator,
                     Declarations& declarations,
                     lispb::FormId form) -> DeclarationHandle;
    auto analyze_module_settings(Sources const& sources,
                                 Tokens const& tokens,
                                 Forms const& forms,
                                 Declarations& declarations,
                                 lispb::Fields const& fields) -> ModuleSettingsId;
    auto analyze_relation(Sources const& sources,
                          Tokens const& tokens,
                          Forms const& forms,
                          Declarations& declarations,
                          lispb::FormId form) -> SemanticRelationId;
    auto analyze_reserved(Sources& sources,
                          Tokens& tokens,
                          Forms& forms,
                          Evaluator& evaluator,
                          Declarations& declarations,
                          lispb::FormId form) -> ChildOccurrenceId;
    auto analyze_projections(Sources& sources,
                             Tokens& tokens,
                             Forms& forms,
                             Evaluator& evaluator,
                             Declarations& declarations,
                             lispb::Fields const& owner,
                             DeclarationHandle declaration) -> std::optional<CppProjection>;
    auto analyze_enum_array(Sources& sources,
                            Tokens& tokens,
                            Forms& forms,
                            Evaluator& evaluator,
                            Declarations& declarations,
                            lispb::FormId form) -> DeclarationHandle;
    auto analyze_enum(Sources& sources,
                      Tokens& tokens,
                      Forms& forms,
                      Evaluator& evaluator,
                      Declarations& declarations,
                      lispb::FormId form,
                      std::vector<EnumeratorId> values = {}) -> DeclarationHandle;
    auto analyze_enumerator(Sources& sources,
                            Tokens& tokens,
                            Forms& forms,
                            Evaluator& evaluator,
                            Declarations& declarations,
                            lispb::Fields const& value) -> EnumeratorId;
    auto analyze_facade_target_storage(Sources const& sources,
                                       Tokens const& tokens,
                                       Forms const& forms,
                                       lispb::FormId form) -> bool;
    auto analyze_facade_access(Sources const& sources,
                               Tokens const& tokens,
                               Forms const& forms,
                               lispb::Fields const& fields,
                               lispb::LanguageKeyword key,
                               lispb::LanguageKeyword fallback) -> lispb::LanguageKeyword;
    auto analyze_facade_method(Sources& sources,
                               Tokens& tokens,
                               Forms& forms,
                               Evaluator& evaluator,
                               Declarations& declarations,
                               lispb::FormId form,
                               std::optional<lispb::LanguageKeyword> access = {}) -> FacadeMethodId;
    auto analyze_facade_friend_kind(Sources const& sources,
                                    Tokens const& tokens,
                                    Forms const& forms,
                                    lispb::Fields const& fields) -> lispb::LanguageKeyword;
    auto analyze_facade(Sources& sources,
                        Tokens& tokens,
                        Forms& forms,
                        Evaluator& evaluator,
                        Declarations& declarations,
                        lispb::FormId form) -> DeclarationHandle;
    auto analyze_control(Sources& sources,
                         Tokens& tokens,
                         Forms& forms,
                         Evaluator& evaluator,
                         Declarations& declarations,
                         lispb::FormId form) -> SettingControlId;
    auto resolve_settings_storage(Sources const& sources,
                                  Tokens const& tokens,
                                  Forms const& forms,
                                  Declarations const& declarations,
                                  lispb::FormId form,
                                  StringId storage,
                                  std::optional<StringId> scope) -> ResolvedSettingsStorage;
    auto analyze_setting(Sources& sources,
                         Tokens& tokens,
                         Forms& forms,
                         Evaluator& evaluator,
                         Declarations& declarations,
                         lispb::FormId form,
                         DeclarationHandle storage,
                         std::optional<StringId> scope) -> SettingId;
    auto analyze_record_member(Sources& sources,
                               Tokens& tokens,
                               Forms& forms,
                               Evaluator& evaluator,
                               Declarations& declarations,
                               lispb::FormId form,
                               bool packed,
                               bool projected) -> ChildOccurrenceId;
    auto analyze_record(Sources& sources,
                        Tokens& tokens,
                        Forms& forms,
                        Evaluator& evaluator,
                        Declarations& declarations,
                        lispb::FormId form) -> DeclarationHandle;
    auto analyze_tagged_union(Sources& sources,
                              Tokens& tokens,
                              Forms& forms,
                              Evaluator& evaluator,
                              Declarations& declarations,
                              lispb::FormId form) -> DeclarationHandle;
    auto analyze_integer_scalar(Sources& sources,
                                Tokens& tokens,
                                Forms& forms,
                                Evaluator& evaluator,
                                Declarations& declarations,
                                lispb::FormId form) -> DeclarationHandle;
    auto analyze_normal_declaration(Sources& sources,
                                    Tokens& tokens,
                                    Forms& forms,
                                    Evaluator& evaluator,
                                    Declarations& declarations,
                                    lispb::FormId form) -> DeclarationHandle;
    auto analyze_external_integer(Sources& sources,
                                  Tokens& tokens,
                                  Forms& forms,
                                  Evaluator& evaluator,
                                  RegisteredTypes& registered,
                                  lispb::FormId form) -> ExternalScalarId;
};

}
