#pragma once

#include <lispb/index.h>

namespace lispb {

struct Functions;
struct Parameters;
struct SettingCategories;
struct SettingControls;
struct Settings;
struct SoaMaskDimensions;

using FunctionId = Index<Functions>;
using ParameterId = Index<Parameters>;
using SettingCategoryId = Index<SettingCategories>;
using SettingControlId = Index<SettingControls>;
using SettingId = Index<Settings>;
using SoaMaskDimensionId = Index<SoaMaskDimensions>;

}
