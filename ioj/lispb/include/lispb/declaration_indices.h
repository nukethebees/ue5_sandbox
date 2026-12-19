#pragma once

#include <lispb/index.h>

namespace lispb {

struct EnumeratorTag;
struct Functions;
struct ParameterTag;
struct ChildOccurrences;
struct SoaColumnTag;

using EnumeratorId = Index<EnumeratorTag>;
using FunctionId = Index<Functions>;
using ParameterId = Index<ParameterTag>;
using ResolvedChildId = Index<ChildOccurrences>;
using SoaColumnId = Index<SoaColumnTag>;

}
