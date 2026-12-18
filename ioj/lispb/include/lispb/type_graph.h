#pragma once

#include <lispb/bit_layout.h>
#include <lispb/child_occurrences.h>
#include <lispb/declaration_indices.h>
#include <lispb/enum_array_schemas.h>
#include <lispb/enum_schemas.h>
#include <lispb/enumerator_schemas.h>
#include <lispb/error_or.h>
#include <lispb/facade_schemas.h>
#include <lispb/function_schemas.h>
#include <lispb/indexed_column.h>
#include <lispb/indices.h>
#include <lispb/integer_scalar_schemas.h>
#include <lispb/language_keyword.h>
#include <lispb/packed_named_code_schemas.h>
#include <lispb/parameter_schemas.h>
#include <lispb/record_schemas.h>
#include <lispb/schema_indices.h>
#include <lispb/schema_initializer.h>
#include <lispb/schema_range.h>
#include <lispb/semantic_relation_schemas.h>
#include <lispb/setting_category_schemas.h>
#include <lispb/setting_control_schemas.h>
#include <lispb/setting_schemas.h>
#include <lispb/soa_mask_dimension_schemas.h>
#include <lispb/soa_member_schemas.h>
#include <lispb/soa_schemas.h>
#include <lispb/soa_types.h>
#include <lispb/tagged_union_schemas.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <span>
#include <vector>

namespace lispb {

struct SettingPath : RecordFieldPath {
    TypeId owner;
};

class TypeGraph {
  public:
    TypeGraph() { register_type(LanguageKeyword::bool_); }
    std::map<TypeId, SchemaInitializer> external_defaults;
    std::map<TypeId, LanguageKeyword> float_formats;

    InitializerValues initializers;
    ChildOccurrences children;
    EnumeratorSchemas enumerators;
    EnumSchemas enums;
    EnumArraySchemas enum_arrays;
    FacadeSchemas facades;
    FunctionSchemas functions;
    IntegerScalarSchemas integer_scalars;
    PackedNamedCodeSchemas packed_named_codes;
    ParameterSchemas parameters;
    RecordSchemas records;
    SemanticRelationSchemas semantic_relations;

    SettingCategorySchemas setting_categories;
    SettingControlSchemas setting_controls;
    SettingSchemas settings;

    SoaMaskDimensionSchemas soa_mask_dimensions;
    SoaMemberSchemas soa_columns;
    SoaSchemas soas;
    TaggedUnionSchemas tagged_unions;

    auto setting(SettingId id) const -> SettingPath { return settings_[id]; }

    auto table(TypeId schema) const -> Table const& { return tables_.at(schema); }
    auto nested(SoaColumnId member) const -> TypeId {
        auto const ref{soa_columns.type[member]};
        auto const id{ref.type};
        return id.kind() == LanguageKeyword::table && ref.plain() ? id : TypeId{};
    }

    auto bit_layout(TypeId id) const -> BitLayout const& { return bit_layouts_[index(id)]; }

    auto name(TypeId id) const -> StringId;
    auto types() const -> std::span<TypeId const> { return types_; }
    auto index(TypeId id) const -> std::uint32_t;
    auto slot_count() const -> std::size_t { return names_.size(); }

  private:
    friend struct SchemaAnalyzer;

    auto register_type(LanguageKeyword kind) -> TypeId;
    void finish_registration();

    IndexedColumn<SettingPath, OneBasedIndex<SettingId>> settings_;
    std::map<TypeId, Table> tables_;
    std::vector<BitLayout> bit_layouts_;

    std::array<std::uint32_t, 256> bases_{};
    std::vector<TypeId> types_;
    std::vector<StringId> names_;
};

}
