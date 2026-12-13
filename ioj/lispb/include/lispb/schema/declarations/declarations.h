#pragma once

#include <lispb/indices.h>
#include <lispb/schema/declarations/child_occurrences.h>
#include <lispb/schema/declarations/declaration_handle.h>
#include <lispb/schema/declarations/declaration_kind.h>
#include <lispb/schema/declarations/enum_schemas.h>
#include <lispb/schema/declarations/enumerator_schemas.h>
#include <lispb/schema/declarations/facade_method_schemas.h>
#include <lispb/schema/declarations/facade_schemas.h>
#include <lispb/schema/declarations/fixed_point_schemas.h>
#include <lispb/schema/declarations/function_schemas.h>
#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/declarations/integer_scalar_operator.h>
#include <lispb/schema/declarations/integer_scalar_schemas.h>
#include <lispb/schema/declarations/integer_varint_schemas.h>
#include <lispb/schema/declarations/linear_quantized_schemas.h>
#include <lispb/schema/declarations/mini_float_schemas.h>
#include <lispb/schema/declarations/module_handle.h>
#include <lispb/schema/declarations/module_kind.h>
#include <lispb/schema/declarations/module_settings_store.h>
#include <lispb/schema/declarations/native_enum_helper.h>
#include <lispb/schema/declarations/normal_module_schemas.h>
#include <lispb/schema/declarations/optional_presence_bit_schemas.h>
#include <lispb/schema/declarations/optional_sentinel_schemas.h>
#include <lispb/schema/declarations/packed_named_code_schemas.h>
#include <lispb/schema/declarations/parameter_schemas.h>
#include <lispb/schema/declarations/record_schemas.h>
#include <lispb/schema/declarations/schema_range.h>
#include <lispb/schema/declarations/semantic_relation_schemas.h>
#include <lispb/schema/declarations/setting_category_schemas.h>
#include <lispb/schema/declarations/setting_control_schemas.h>
#include <lispb/schema/declarations/setting_schemas.h>
#include <lispb/schema/declarations/settings_module_schemas.h>
#include <lispb/schema/declarations/soa_mask_dimension_schemas.h>
#include <lispb/schema/declarations/soa_member_schemas.h>
#include <lispb/schema/declarations/soa_schemas.h>
#include <lispb/schema/declarations/tagged_union_schemas.h>
#include <lispb/schema/declarations/type_refs.h>
#include <lispb/schema/declarations/umbrella_module_schemas.h>
#include <lispb/schema/declarations/union_schemas.h>

#include <cassert>
#include <concepts>
#include <cstdint>
#include <initializer_list>
#include <limits>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace lispb {
class Strings;
}
namespace lispb {

class Declarations {
  public:
    explicit Declarations(Strings& strings)
        : strings_{&strings} {}
    auto strings() const -> Strings& { return *strings_; }
    auto module_settings(ModuleHandle id) const -> ModuleSettingsId;
    [[nodiscard]] auto expanded_declarations(ModuleHandle module) const
        -> std::vector<DeclarationHandle>;
    void clear();
    template <typename Id>
    [[nodiscard]] auto items(SchemaRange<Id> range) const -> std::span<Id const> {
        return std::span<Id const>{item_storage<Id>()}.subspan(range.offset, range.count);
    }

    template <typename Id>
    [[nodiscard]] auto range(std::span<Id const> values) -> SchemaRange<Id> {
        auto& items{item_storage<Id>()};
        assert(items.size() + values.size() <= std::numeric_limits<std::uint32_t>::max());
        SchemaRange<Id> const result{static_cast<std::uint32_t>(items.size()),
                                     static_cast<std::uint32_t>(values.size())};
        items.insert(items.end(), values.begin(), values.end());
        return result;
    }

    template <typename Id>
    [[nodiscard]] auto range(std::vector<Id> const& values) -> SchemaRange<Id> {
        return range(std::span<Id const>{values});
    }

    template <typename Id>
    [[nodiscard]] auto range(std::initializer_list<Id> values) -> SchemaRange<Id> {
        return range(std::span<Id const>{values.begin(), values.size()});
    }

    InitializerValues initializers;
    ChildOccurrences child_occurrences;
    EnumeratorSchemas enumerators;
    EnumSchemas enums;
    FacadeMethodSchemas facade_methods;
    FacadeSchemas facades;
    FixedPointSchemas fixed_points;
    FunctionSchemas functions;
    IntegerScalarSchemas integer_scalars;
    IntegerVarintSchemas integer_varints;
    LinearQuantizedSchemas linear_quantizeds;
    MiniFloatSchemas mini_floats;
    ModuleSettingsStore module_settings_store;
    NormalModuleSchemas normal_modules;
    OptionalPresenceBitSchemas optional_presence_bits;
    OptionalSentinelSchemas optional_sentinels;
    PackedNamedCodeSchemas packed_named_codes;
    ParameterSchemas parameters;
    RecordSchemas records;
    SemanticRelationSchemas semantic_relations;
    SettingCategorySchemas setting_categories;
    SettingControlSchemas setting_controls;
    SettingSchemas settings;
    SettingsModuleSchemas settings_modules;
    SoaMaskDimensionSchemas soa_mask_dimensions;
    SoaMemberSchemas soa_members;
    SoaSchemas soas;
    TaggedUnionSchemas tagged_unions;
    TypeRefs type_refs;
    UmbrellaModuleSchemas umbrella_modules;
    UnionSchemas unions;
  private:
    template <typename Id>
    auto item_storage() const -> std::vector<Id> const& {
        if constexpr (std::same_as<Id, ChildOccurrenceId>) {
            return child_occurrence_items_;
        } else if constexpr (std::same_as<Id, TypeRefId>) {
            return type_ref_items_;
        } else if constexpr (std::same_as<Id, DeclarationHandle>) {
            return declaration_handle_items_;
        } else if constexpr (std::same_as<Id, EnumeratorId>) {
            return enumerator_id_items_;
        } else if constexpr (std::same_as<Id, FacadeMethodId>) {
            return facade_method_id_items_;
        } else if constexpr (std::same_as<Id, FunctionSchemaId>) {
            return function_schema_id_items_;
        } else if constexpr (std::same_as<Id, IntegerScalarOperator>) {
            return integer_scalar_operator_items_;
        } else if constexpr (std::same_as<Id, NativeEnumHelper>) {
            return native_enum_helper_items_;
        } else if constexpr (std::same_as<Id, PackedNamedCodeId>) {
            return packed_named_code_id_items_;
        } else if constexpr (std::same_as<Id, ParameterId>) {
            return parameter_id_items_;
        } else if constexpr (std::same_as<Id, RecordGroup>) {
            return record_group_items_;
        } else if constexpr (std::same_as<Id, SettingCategoryId>) {
            return setting_category_id_items_;
        } else if constexpr (std::same_as<Id, SettingId>) {
            return setting_id_items_;
        } else if constexpr (std::same_as<Id, SoaMaskDimensionId>) {
            return soa_mask_dimension_id_items_;
        } else if constexpr (std::same_as<Id, SoaMemberId>) {
            return soa_member_id_items_;
        } else if constexpr (std::same_as<Id, StringId>) {
            return string_id_items_;
        } else {
            static_assert(sizeof(Id) == 0, "unsupported schema range");
        }
    }

    template <typename Id>
    auto item_storage() -> std::vector<Id>& {
        return const_cast<std::vector<Id>&>(std::as_const(*this).item_storage<Id>());
    }

    Strings* strings_;
    std::vector<ChildOccurrenceId> child_occurrence_items_;
    std::vector<TypeRefId> type_ref_items_;
    std::vector<DeclarationHandle> declaration_handle_items_;
    std::vector<EnumeratorId> enumerator_id_items_;
    std::vector<FacadeMethodId> facade_method_id_items_;
    std::vector<FunctionSchemaId> function_schema_id_items_;
    std::vector<IntegerScalarOperator> integer_scalar_operator_items_;
    std::vector<NativeEnumHelper> native_enum_helper_items_;
    std::vector<PackedNamedCodeId> packed_named_code_id_items_;
    std::vector<ParameterId> parameter_id_items_;
    std::vector<RecordGroup> record_group_items_;
    std::vector<SettingCategoryId> setting_category_id_items_;
    std::vector<SettingId> setting_id_items_;
    std::vector<SoaMaskDimensionId> soa_mask_dimension_id_items_;
    std::vector<SoaMemberId> soa_member_id_items_;
    std::vector<StringId> string_id_items_;
};

}
