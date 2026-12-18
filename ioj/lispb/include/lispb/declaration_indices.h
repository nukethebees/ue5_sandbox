#pragma once

#include <lispb/index.h>

namespace lispb {

struct Enumerators;
struct Functions;
struct PackedNamedCodes;
struct Parameters;
struct ChildOccurrences;
struct SemanticRelations;
struct SettingCategories;
struct SettingControls;
struct Settings;
struct SoaMaskDimensions;
struct SoaColumns;

using EnumeratorId = Index<Enumerators>;
using FunctionId = Index<Functions>;
using PackedNamedCodeId = Index<PackedNamedCodes>;
using ParameterId = Index<Parameters>;
using ResolvedChildId = Index<ChildOccurrences>;
using SemanticRelationId = Index<SemanticRelations>;
using SettingCategoryId = Index<SettingCategories>;
using SettingControlId = Index<SettingControls>;
using SettingId = Index<Settings>;
using SoaMaskDimensionId = Index<SoaMaskDimensions>;
using SoaColumnId = Index<SoaColumns>;

}
