#pragma once
#include <lispb/indices.h>
#include <lispb/schema/declarations/cpp_projection.h>
#include <lispb/schema/declarations/declaration_handle.h>
#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/declarations/packed_integer_value.h>
#include <lispb/schema/declarations/schema_initializer.h>
#include <lispb/syntax/parser.h>
#include <lispb/syntax/syntax.h>

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace lispb {
class Fields;
}

namespace lispb::codegen {

class Declarations;
class RegisteredTypes;
struct TypeRegistry;
struct ModuleHandle;
struct ExternalScalarId;
enum class Access : std::uint8_t;
enum class RecordKind : std::uint8_t;
enum class SchemaProperty : std::uint8_t;
enum class NativeEnumHelper : std::uint8_t;
enum class PackedBitOrder : std::uint8_t;
enum class PackedByteOrder : std::uint8_t;
enum class SemanticRelationUnit : std::uint8_t;
enum class SettingDevice : std::uint8_t;

struct ParsedTypeDefinition {
    lispb::StringId name;
    RegisteredTypeId type;
};

struct ResolvedSettingsStorage {
    DeclarationHandle record;
    ModuleSettingsId owner;
};

class SchemaParser {
  public:
    explicit SchemaParser(lispb::Syntax& syntax);
    auto parse_module(Declarations& declarations, lispb::FormId const form) -> ModuleHandle;
    auto parse_type_definition(lispb::FormId const form, TypeRegistry& registry)
        -> ParsedTypeDefinition;
  private:
    auto optional_text_id(lispb::Fields const& fields, SchemaProperty const key)
        -> std::optional<lispb::StringId>;
    auto parse_export_specifier(lispb::Fields const& fields) -> lispb::StringId;
    auto optional_identifier(lispb::Fields const& fields, SchemaProperty const key)
        -> std::optional<lispb::StringId>;
    auto text_id_list(lispb::FormId const form, std::string_view const purpose)
        -> std::vector<lispb::StringId>;
    auto identifier_list(lispb::FormId const form, std::string_view const purpose)
        -> std::vector<lispb::StringId>;
    auto text_id_list_or(lispb::Fields const& fields, SchemaProperty const key)
        -> std::vector<lispb::StringId>;
    auto identifier_list_or(lispb::Fields const& fields, SchemaProperty const key)
        -> std::vector<lispb::StringId>;
    auto unsigned_integer(lispb::FormId const form, std::string_view const purpose)
        -> std::uint64_t;
    auto packed_integer(lispb::FormId const form, std::string_view const purpose)
        -> PackedIntegerValue;
    auto optional_text(lispb::Fields const& fields, SchemaProperty const key)
        -> std::optional<std::string>;
    auto cpp_lines_or(lispb::Fields const& fields, SchemaProperty const key)
        -> std::vector<lispb::StringId>;
    auto boolean_or(lispb::Fields const& fields,
                    SchemaProperty const key,
                    bool const fallback = false) -> bool;
    auto parse_type_ref(Declarations& declarations, lispb::FormId const form) -> TypeRefId;
    auto type_ref_list(Declarations& declarations,
                       lispb::FormId const form,
                       std::string_view const purpose) -> std::vector<TypeRefId>;
    auto parse_initializer(Declarations& declarations,
                           lispb::Fields const& fields,
                           SchemaProperty key) -> std::optional<SchemaInitializer>;
    auto parse_parameter(Declarations& declarations, lispb::FormId const form) -> ParameterId;
    auto parse_function(Declarations& declarations,
                        lispb::FormId const form,
                        bool soa_owner = false) -> FunctionSchemaId;
    auto parse_member(Declarations& declarations, lispb::FormId const form) -> SoaMemberId;
    auto parse_soa(Declarations& declarations, lispb::FormId const form) -> DeclarationHandle;
    auto parse_module_settings(Declarations& declarations, lispb::Fields const& fields)
        -> ModuleSettingsId;
    auto parse_native_enum_helper(lispb::FormId const form) -> NativeEnumHelper;
    auto parse_relation(Declarations& declarations, lispb::FormId const form) -> SemanticRelationId;
    auto parse_semantic_relation_unit(lispb::FormId const form) -> SemanticRelationUnit;
    auto parse_packed_byte_order(lispb::FormId const form) -> PackedByteOrder;
    auto parse_packed_bit_order(lispb::FormId const form) -> PackedBitOrder;
    auto parse_reserved(Declarations& declarations, lispb::FormId form) -> ChildOccurrenceId;
    auto parse_projections(Declarations& declarations, lispb::Fields const& owner)
        -> std::optional<CppProjection>;
    auto parse_enum(Declarations& declarations,
                    lispb::FormId form,
                    std::vector<EnumeratorId> values = {}) -> DeclarationHandle;
    auto parse_enumerator(Declarations& declarations, lispb::Fields const& value) -> EnumeratorId;
    auto parse_facade_target_storage(lispb::FormId const form) -> bool;
    auto parse_facade_access(lispb::Fields const& fields, SchemaProperty key, Access fallback)
        -> Access;
    auto parse_facade_method(Declarations& declarations,
                             lispb::FormId form,
                             std::optional<Access> access = {}) -> FacadeMethodId;
    auto parse_facade_friend_kind(lispb::Fields const& fields) -> RecordKind;
    auto parse_facade(Declarations& declarations, lispb::FormId const form) -> DeclarationHandle;
    auto parse_setting_device(lispb::FormId const form) -> SettingDevice;
    auto parse_control(Declarations& declarations, lispb::FormId const form) -> SettingControlId;
    auto resolve_settings_storage(Declarations const& declarations,
                                  lispb::FormId form,
                                  StringId storage,
                                  std::optional<StringId> scope) -> ResolvedSettingsStorage;
    auto parse_setting(Declarations& declarations,
                       lispb::FormId const form,
                       DeclarationHandle storage,
                       std::optional<StringId> scope) -> SettingId;
    auto parse_record_member(Declarations& declarations, lispb::FormId const form)
        -> ChildOccurrenceId;
    auto parse_record(Declarations& declarations, lispb::FormId const form) -> DeclarationHandle;
    auto parse_union(Declarations& declarations, lispb::FormId form) -> DeclarationHandle;
    auto parse_tagged_union(Declarations& declarations, lispb::FormId form) -> DeclarationHandle;
    auto parse_integer_scalar(Declarations& declarations, lispb::FormId const form)
        -> DeclarationHandle;
    auto parse_linear_quantized(Declarations& declarations, lispb::FormId const form)
        -> DeclarationHandle;
    auto parse_integer_varint(Declarations& declarations, lispb::FormId const form)
        -> DeclarationHandle;
    auto parse_fixed_point(Declarations& declarations, lispb::FormId const form)
        -> DeclarationHandle;
    auto parse_mini_float(Declarations& declarations, lispb::FormId const form)
        -> DeclarationHandle;
    auto parse_optional_sentinel(Declarations& declarations, lispb::FormId const form)
        -> DeclarationHandle;
    auto parse_optional_presence_bit(Declarations& declarations, lispb::FormId const form)
        -> DeclarationHandle;
    auto parse_normal_declaration(Declarations& declarations, lispb::FormId const form)
        -> DeclarationHandle;
    auto parse_external_integer(RegisteredTypes& registered, lispb::FormId const form)
        -> ExternalScalarId;
    lispb::Syntax& syntax_;
    lispb::Parser parser_;
    lispb::Evaluator& evaluator_{syntax_.evaluator()};
};

}
