#pragma once
#include <lispb/indices.h>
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
}

namespace lispb {

class Declarations;
class RegisteredTypes;
struct TypeRegistry;
struct TypeBinding;
struct ModuleHandle;
struct ExternalScalarId;
namespace cpp {
enum class Access : std::uint8_t;
}
namespace cpp {
enum class RecordKind : std::uint8_t;
}
enum class SchemaProperty : std::uint8_t;
enum class NativeEnumHelper : std::uint8_t;
enum class PackedBitOrder : std::uint8_t;
enum class PackedByteOrder : std::uint8_t;
enum class SemanticRelationUnit : std::uint8_t;
enum class SettingDevice : std::uint8_t;

struct ResolvedSettingsStorage {
    DeclarationHandle record;
    ModuleSettingsId owner;
};

class SchemaAnalyzer {
  public:
    explicit SchemaAnalyzer(lispb::Syntax& syntax);
    auto analyze_module(Declarations& declarations, lispb::FormId form) -> ModuleHandle;
    auto analyze_type_definition(lispb::FormId form, TypeRegistry& registry) -> TypeBinding;
  private:
    auto optional_text_id(lispb::Fields const& fields, SchemaProperty key)
        -> std::optional<lispb::StringId>;
    auto analyze_export_specifier(lispb::Fields const& fields) -> lispb::StringId;
    auto optional_identifier(lispb::Fields const& fields, SchemaProperty key)
        -> std::optional<lispb::StringId>;
    auto text_id_list(lispb::FormId form, std::string_view purpose) -> std::vector<lispb::StringId>;
    auto identifier_list(lispb::FormId form, std::string_view purpose)
        -> std::vector<lispb::StringId>;
    auto text_id_list_or(lispb::Fields const& fields, SchemaProperty key)
        -> std::vector<lispb::StringId>;
    auto identifier_list_or(lispb::Fields const& fields, SchemaProperty key)
        -> std::vector<lispb::StringId>;
    auto unsigned_integer(lispb::FormId form, std::string_view purpose) -> std::uint64_t;
    auto packed_integer(lispb::FormId form, std::string_view purpose) -> PackedIntegerValue;
    auto optional_text(lispb::Fields const& fields, SchemaProperty key)
        -> std::optional<std::string>;
    auto cpp_lines_or(lispb::Fields const& fields, SchemaProperty key)
        -> std::vector<lispb::StringId>;
    auto boolean_or(lispb::Fields const& fields, SchemaProperty key, bool fallback = false) -> bool;
    auto analyze_type_ref(Declarations& declarations, lispb::FormId form) -> TypeRefId;
    auto analyze_initializer(Declarations& declarations,
                             lispb::Fields const& fields,
                             SchemaProperty key) -> std::optional<SchemaInitializer>;
    auto analyze_parameter(Declarations& declarations, lispb::FormId form) -> ParameterId;
    auto analyze_function(Declarations& declarations, lispb::FormId form, bool soa_owner = false)
        -> FunctionSchemaId;
    auto analyze_member(Declarations& declarations, lispb::FormId form) -> SoaMemberId;
    void analyze_links(Declarations& declarations,
                       FormId form,
                       struct LinkedTables& links,
                       std::vector<DeclarationHandle>& output);
    auto analyze_soa(Declarations& declarations, lispb::FormId form) -> DeclarationHandle;
    auto analyze_module_settings(Declarations& declarations, lispb::Fields const& fields)
        -> ModuleSettingsId;
    auto analyze_native_enum_helper(lispb::FormId form) -> NativeEnumHelper;
    auto analyze_relation(Declarations& declarations, lispb::FormId form) -> SemanticRelationId;
    auto analyze_semantic_relation_unit(lispb::FormId form) -> SemanticRelationUnit;
    auto analyze_packed_byte_order(lispb::FormId form) -> PackedByteOrder;
    auto analyze_packed_bit_order(lispb::FormId form) -> PackedBitOrder;
    auto analyze_reserved(Declarations& declarations, lispb::FormId form) -> ChildOccurrenceId;
    auto analyze_projections(Declarations& declarations, lispb::Fields const& owner)
        -> std::optional<CppProjection>;
    auto analyze_enum(Declarations& declarations,
                      lispb::FormId form,
                      std::vector<EnumeratorId> values = {}) -> DeclarationHandle;
    auto analyze_enumerator(Declarations& declarations, lispb::Fields const& value) -> EnumeratorId;
    auto analyze_facade_target_storage(lispb::FormId form) -> bool;
    auto analyze_facade_access(lispb::Fields const& fields,
                               SchemaProperty key,
                               cpp::Access fallback) -> cpp::Access;
    auto analyze_facade_method(Declarations& declarations,
                               lispb::FormId form,
                               std::optional<cpp::Access> access = {}) -> FacadeMethodId;
    auto analyze_facade_friend_kind(lispb::Fields const& fields) -> cpp::RecordKind;
    auto analyze_facade(Declarations& declarations, lispb::FormId form) -> DeclarationHandle;
    auto analyze_setting_device(lispb::FormId form) -> SettingDevice;
    auto analyze_control(Declarations& declarations, lispb::FormId form) -> SettingControlId;
    auto resolve_settings_storage(Declarations const& declarations,
                                  lispb::FormId form,
                                  StringId storage,
                                  std::optional<StringId> scope) -> ResolvedSettingsStorage;
    auto analyze_setting(Declarations& declarations,
                         lispb::FormId form,
                         DeclarationHandle storage,
                         std::optional<StringId> scope) -> SettingId;
    auto analyze_record_member(Declarations& declarations, lispb::FormId form) -> ChildOccurrenceId;
    auto analyze_record(Declarations& declarations, lispb::FormId form) -> DeclarationHandle;
    auto analyze_union(Declarations& declarations, lispb::FormId form) -> DeclarationHandle;
    auto analyze_tagged_union(Declarations& declarations, lispb::FormId form) -> DeclarationHandle;
    auto analyze_integer_scalar(Declarations& declarations, lispb::FormId form)
        -> DeclarationHandle;
    auto analyze_linear_quantized(Declarations& declarations, lispb::FormId form)
        -> DeclarationHandle;
    auto analyze_integer_varint(Declarations& declarations, lispb::FormId form)
        -> DeclarationHandle;
    auto analyze_fixed_point(Declarations& declarations, lispb::FormId form) -> DeclarationHandle;
    auto analyze_mini_float(Declarations& declarations, lispb::FormId form) -> DeclarationHandle;
    auto analyze_optional_sentinel(Declarations& declarations, lispb::FormId form)
        -> DeclarationHandle;
    auto analyze_optional_presence_bit(Declarations& declarations, lispb::FormId form)
        -> DeclarationHandle;
    auto analyze_normal_declaration(Declarations& declarations, lispb::FormId form)
        -> DeclarationHandle;
    auto analyze_external_integer(RegisteredTypes& registered, lispb::FormId form)
        -> ExternalScalarId;
    lispb::Syntax& syntax_;
    lispb::Evaluator& evaluator_{syntax_.evaluator()};
};

}
