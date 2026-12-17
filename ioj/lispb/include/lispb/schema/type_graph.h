#pragma once

#include <lispb/error_or.h>
#include <lispb/indexed_column.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/schema/bit_layout.h>
#include <lispb/schema/declarations/child_occurrences.h>
#include <lispb/schema/declarations/enum_array_schemas.h>
#include <lispb/schema/declarations/enum_schemas.h>
#include <lispb/schema/declarations/enumerator_schemas.h>
#include <lispb/schema/declarations/facade_schemas.h>
#include <lispb/schema/declarations/function_schemas.h>
#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/declarations/integer_scalar_schemas.h>
#include <lispb/schema/declarations/module_handle.h>
#include <lispb/schema/declarations/module_settings_store.h>
#include <lispb/schema/declarations/output_groups.h>
#include <lispb/schema/declarations/packed_named_code_schemas.h>
#include <lispb/schema/declarations/parameter_schemas.h>
#include <lispb/schema/declarations/record_schemas.h>
#include <lispb/schema/declarations/schema_initializer.h>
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
#include <lispb/schema/enum_domains.h>
#include <lispb/schema/indices.h>
#include <lispb/schema/soa_types.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <span>
#include <vector>

namespace lispb {
struct CppMapping {
    StringId spelling;
    StringId header;
    SourceSpan span;
};

class TypeGraph {
  public:
    TypeGraph() { register_type(LanguageKeyword::bool_); }
    std::vector<ModuleHandle> modules;
    auto module_settings(ModuleHandle id) const -> ModuleSettingsId;

    std::map<TypeId, CppMapping> mappings;
    std::map<TypeId, SchemaInitializer> external_defaults;
    std::map<TypeId, LanguageKeyword> float_formats;
    StringId constructors_path;

    InitializerValues initializers;
    ChildOccurrences children;
    EnumeratorSchemas enumerators;
    EnumSchemas enums;
    EnumArraySchemas enum_arrays;
    FacadeSchemas facades;
    FunctionSchemas functions;
    IntegerDomains integer_domains;
    IntegerScalarSchemas integer_scalars;
    ModuleSettingsStore module_settings_store;
    OutputGroups output_groups;
    PackedNamedCodeSchemas packed_named_codes;
    ParameterSchemas parameters;
    RecordSchemas records;
    SemanticRelationSchemas semantic_relations;

    SettingCategorySchemas setting_categories;
    SettingControlSchemas setting_controls;
    SettingSchemas settings;
    SettingsModuleSchemas settings_modules;

    SoaMaskDimensionSchemas soa_mask_dimensions;
    SoaMemberSchemas soa_columns;
    SoaSchemas soas;
    TaggedUnionSchemas tagged_unions;

    TypeRefs type_refs;
    auto register_type(LanguageKeyword kind) -> TypeId;
    void finish_registration();
    auto type(TypeRefId reference) const -> TypeId { return type_refs.target[reference]; }
    auto setting(SettingId id) const -> RecordFieldPath { return settings_[id]; }

    auto enum_domains() const -> EnumDomains const& { return enum_domains_; }
    auto table(TypeId schema) const -> Table const& { return tables_.at(schema); }
    auto nested(SoaColumnId member) const -> TypeId {
        auto const ref{soa_columns.type[member]};
        auto const id{type(ref)};
        return id.kind() == LanguageKeyword::table && type_refs.plain(ref) ? id : TypeId{};
    }

    auto bit_layout(TypeId id) const -> BitLayout const& { return bit_layouts_[index(id)]; }

    auto name(TypeId id) const -> StringId;
    auto types() const -> std::span<TypeId const> { return types_; }
    auto index(TypeId id) const -> std::uint32_t;
    auto slot_count() const -> std::size_t { return names_.size(); }

  private:
    friend struct SchemaAnalyzer;

    EnumDomains enum_domains_;
    IndexedColumn<RecordFieldPath, OneBasedIndex<SettingId>> settings_;
    std::map<TypeId, Table> tables_;
    std::vector<BitLayout> bit_layouts_;

    std::array<std::uint32_t, 256> bases_{};
    std::vector<TypeId> types_;
    std::vector<StringId> names_;
};

}
