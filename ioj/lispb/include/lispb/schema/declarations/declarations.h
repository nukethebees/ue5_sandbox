#pragma once

#include <lispb/indices.h>
#include <lispb/language_keyword.h>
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
#include <lispb/schema/indices.h>
#include <lispb/syntax/indices.h>
#include <lispb/syntax/source_span.h>

#include <cassert>
#include <concepts>
#include <cstdint>
#include <initializer_list>
#include <limits>
#include <map>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace lispb {
class Strings;
}

namespace lispb {

struct CppMapping {
    StringId spelling;
    StringId header;
    SourceSpan span;
};

class Declarations {
  public:
    auto module_settings(ModuleHandle id) const -> ModuleSettingsId;
    [[nodiscard]] auto expanded_declarations(ModuleHandle module) const -> std::vector<TypeId>;

    std::map<TypeId, CppMapping> mappings;
    std::map<TypeId, SchemaInitializer> external_defaults;
    std::map<TypeId, LanguageKeyword> float_formats;
    StringId constructors_path;

    InitializerValues initializers;
    ChildOccurrences child_occurrences;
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
    SoaMemberSchemas soa_members;
    SoaSchemas soas;
    TaggedUnionSchemas tagged_unions;
};

}
