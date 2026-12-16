#pragma once
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/schema/declarations/cpp_projection.h>
#include <lispb/schema/declarations/declaration_handle.h>
#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/declarations/packed_integer_value.h>
#include <lispb/schema/declarations/schema_initializer.h>
#include <lispb/syntax/syntax.h>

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
    auto analyze_module(Syntax& syntax,
                        Evaluator& evaluator,
                        Declarations& declarations,
                        lispb::FormId form) -> ModuleHandle;
    auto analyze_type_definition(Syntax& syntax,
                                 Evaluator& evaluator,
                                 lispb::FormId form,
                                 TypeRegistry& registry) -> TypeBinding;
  private:
    auto optional_text_id(Syntax& syntax, lispb::Fields const& fields, lispb::LanguageKeyword key)
        -> std::optional<lispb::StringId>;
    auto analyze_export_specifier(Syntax& syntax, lispb::Fields const& fields) -> lispb::StringId;
    auto optional_identifier(Syntax& syntax,
                             lispb::Fields const& fields,
                             lispb::LanguageKeyword key) -> std::optional<lispb::StringId>;
    auto text_id_list(Syntax& syntax, lispb::FormId form, std::string_view purpose)
        -> std::vector<lispb::StringId>;
    auto identifier_list(Syntax& syntax, lispb::FormId form, std::string_view purpose)
        -> std::vector<lispb::StringId>;
    auto text_id_list_or(Syntax& syntax, lispb::Fields const& fields, lispb::LanguageKeyword key)
        -> std::vector<lispb::StringId>;
    auto identifier_list_or(Syntax& syntax, lispb::Fields const& fields, lispb::LanguageKeyword key)
        -> std::vector<lispb::StringId>;
    auto unsigned_integer(Syntax& syntax,
                          Evaluator& evaluator,
                          lispb::FormId form,
                          std::string_view purpose) -> std::uint64_t;
    auto packed_integer(Syntax& syntax,
                        Evaluator& evaluator,
                        lispb::FormId form,
                        std::string_view purpose) -> PackedIntegerValue;
    auto optional_text(Syntax& syntax, lispb::Fields const& fields, lispb::LanguageKeyword key)
        -> std::optional<std::string>;
    auto cpp_lines_or(Syntax& syntax, lispb::Fields const& fields, lispb::LanguageKeyword key)
        -> std::vector<lispb::StringId>;
    auto boolean_or(Syntax& syntax,
                    Evaluator& evaluator,
                    lispb::Fields const& fields,
                    lispb::LanguageKeyword key,
                    bool fallback = false) -> bool;
    auto analyze_type_ref(Syntax& syntax, Declarations& declarations, lispb::FormId form)
        -> TypeRefId;
    auto analyze_initializer(Syntax& syntax,
                             Evaluator& evaluator,
                             Declarations& declarations,
                             lispb::Fields const& fields,
                             lispb::LanguageKeyword context) -> std::optional<SchemaInitializer>;
    auto analyze_parameter(Syntax& syntax,
                           Evaluator& evaluator,
                           Declarations& declarations,
                           lispb::FormId form) -> ParameterId;
    auto analyze_function(Syntax& syntax,
                          Evaluator& evaluator,
                          Declarations& declarations,
                          lispb::FormId form,
                          bool soa_owner = false) -> FunctionSchemaId;
    auto analyze_member(Syntax& syntax,
                        Evaluator& evaluator,
                        Declarations& declarations,
                        lispb::FormId form) -> SoaMemberId;
    auto analyze_soa(Syntax& syntax,
                     Evaluator& evaluator,
                     Declarations& declarations,
                     lispb::FormId form) -> DeclarationHandle;
    auto analyze_module_settings(Syntax& syntax,
                                 Declarations& declarations,
                                 lispb::Fields const& fields) -> ModuleSettingsId;
    auto analyze_relation(Syntax& syntax, Declarations& declarations, lispb::FormId form)
        -> SemanticRelationId;
    auto analyze_reserved(Syntax& syntax,
                          Evaluator& evaluator,
                          Declarations& declarations,
                          lispb::FormId form) -> ChildOccurrenceId;
    auto analyze_projections(Syntax& syntax,
                             Evaluator& evaluator,
                             Declarations& declarations,
                             lispb::Fields const& owner,
                             DeclarationHandle declaration) -> std::optional<CppProjection>;
    auto analyze_enum_array(Syntax& syntax,
                            Evaluator& evaluator,
                            Declarations& declarations,
                            lispb::FormId form) -> DeclarationHandle;
    auto analyze_enum(Syntax& syntax,
                      Evaluator& evaluator,
                      Declarations& declarations,
                      lispb::FormId form,
                      std::vector<EnumeratorId> values = {}) -> DeclarationHandle;
    auto analyze_enumerator(Syntax& syntax,
                            Evaluator& evaluator,
                            Declarations& declarations,
                            lispb::Fields const& value) -> EnumeratorId;
    auto analyze_facade_target_storage(Syntax& syntax, lispb::FormId form) -> bool;
    auto analyze_facade_access(Syntax& syntax,
                               lispb::Fields const& fields,
                               lispb::LanguageKeyword key,
                               lispb::LanguageKeyword fallback) -> lispb::LanguageKeyword;
    auto analyze_facade_method(Syntax& syntax,
                               Evaluator& evaluator,
                               Declarations& declarations,
                               lispb::FormId form,
                               std::optional<lispb::LanguageKeyword> access = {}) -> FacadeMethodId;
    auto analyze_facade_friend_kind(Syntax& syntax, lispb::Fields const& fields)
        -> lispb::LanguageKeyword;
    auto analyze_facade(Syntax& syntax,
                        Evaluator& evaluator,
                        Declarations& declarations,
                        lispb::FormId form) -> DeclarationHandle;
    auto analyze_control(Syntax& syntax,
                         Evaluator& evaluator,
                         Declarations& declarations,
                         lispb::FormId form) -> SettingControlId;
    auto resolve_settings_storage(Syntax& syntax,
                                  Declarations const& declarations,
                                  lispb::FormId form,
                                  StringId storage,
                                  std::optional<StringId> scope) -> ResolvedSettingsStorage;
    auto analyze_setting(Syntax& syntax,
                         Evaluator& evaluator,
                         Declarations& declarations,
                         lispb::FormId form,
                         DeclarationHandle storage,
                         std::optional<StringId> scope) -> SettingId;
    auto analyze_record_member(Syntax& syntax,
                               Evaluator& evaluator,
                               Declarations& declarations,
                               lispb::FormId form,
                               bool packed,
                               bool projected) -> ChildOccurrenceId;
    auto analyze_record(Syntax& syntax,
                        Evaluator& evaluator,
                        Declarations& declarations,
                        lispb::FormId form) -> DeclarationHandle;
    auto analyze_tagged_union(Syntax& syntax,
                              Evaluator& evaluator,
                              Declarations& declarations,
                              lispb::FormId form) -> DeclarationHandle;
    auto analyze_integer_scalar(Syntax& syntax,
                                Evaluator& evaluator,
                                Declarations& declarations,
                                lispb::FormId form) -> DeclarationHandle;
    auto analyze_normal_declaration(Syntax& syntax,
                                    Evaluator& evaluator,
                                    Declarations& declarations,
                                    lispb::FormId form) -> DeclarationHandle;
    auto analyze_external_integer(Syntax& syntax,
                                  Evaluator& evaluator,
                                  RegisteredTypes& registered,
                                  lispb::FormId form) -> ExternalScalarId;
};

}
