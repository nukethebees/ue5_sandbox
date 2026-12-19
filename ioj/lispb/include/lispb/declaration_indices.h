#pragma once

#include <lispb/index.h>

namespace lispb {

struct EnumeratorTag;
struct Functions;
struct PackedNamedCodes;
struct ParameterTag;
struct ChildOccurrences;
struct SoaMaskDimensions;
struct SoaColumns;

using EnumeratorId = Index<EnumeratorTag>;
using FunctionId = Index<Functions>;
using PackedNamedCodeId = Index<PackedNamedCodes>;
using ParameterId = Index<ParameterTag>;
using ResolvedChildId = Index<ChildOccurrences>;
using SoaMaskDimensionId = Index<SoaMaskDimensions>;
using SoaColumnId = Index<SoaColumns>;

}
