#pragma once

#include <lispb/index.h>

namespace lispb {

struct IntegerDomains;
using IntegerDomainId = Index<IntegerDomains>;
struct EnumeratorSchemas;
struct FunctionSchemas;
struct ModuleSettingsStore;
struct PackedNamedCodeSchemas;
struct ParameterSchemas;
struct ChildOccurrences;
struct SemanticRelationSchemas;
struct SettingCategorySchemas;
struct SettingControlSchemas;
struct SettingSchemas;
struct SoaMaskDimensionSchemas;
struct SoaMemberSchemas;
struct TypeRefs;

using EnumeratorId = Index<EnumeratorSchemas>;
using FunctionSchemaId = Index<FunctionSchemas>;
using ModuleSettingsId = Index<ModuleSettingsStore>;
using PackedNamedCodeId = Index<PackedNamedCodeSchemas>;
using ParameterId = Index<ParameterSchemas>;
using ChildOccurrenceId = Index<ChildOccurrences>;
using SemanticRelationId = Index<SemanticRelationSchemas>;
using SettingCategoryId = Index<SettingCategorySchemas>;
using SettingControlId = Index<SettingControlSchemas>;
using SettingId = Index<SettingSchemas>;
using SoaMaskDimensionId = Index<SoaMaskDimensionSchemas>;
using SoaMemberId = Index<SoaMemberSchemas>;
using TypeRefId = Index<TypeRefs>;

[[nodiscard]] constexpr auto is_valid(TypeRefId id) -> bool {
    return id.value != 0;
}

}
