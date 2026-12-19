#pragma once

#include <lispb/index.h>

namespace lispb {

struct EnumeratorTag;
struct RecordMemberTag;
struct SoaColumnTag;

using EnumeratorId = Index<EnumeratorTag>;
using RecordMemberId = Index<RecordMemberTag>;
using SoaColumnId = Index<SoaColumnTag>;

}
