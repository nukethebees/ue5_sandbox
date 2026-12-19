#pragma once

#include <lispb/index.h>

namespace lispb {

struct EnumeratorTag;
struct ChildOccurrences;
struct SoaColumnTag;

using EnumeratorId = Index<EnumeratorTag>;
using ResolvedChildId = Index<ChildOccurrences>;
using SoaColumnId = Index<SoaColumnTag>;

}
