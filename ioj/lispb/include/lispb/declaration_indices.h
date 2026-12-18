#pragma once

#include <lispb/index.h>

namespace lispb {

struct Enumerators;
struct PackedNamedCodes;
struct ChildOccurrences;
struct SemanticRelations;
struct SoaColumns;

using EnumeratorId = Index<Enumerators>;
using PackedNamedCodeId = Index<PackedNamedCodes>;
using ResolvedChildId = Index<ChildOccurrences>;
using SemanticRelationId = Index<SemanticRelations>;
using SoaColumnId = Index<SoaColumns>;

}
