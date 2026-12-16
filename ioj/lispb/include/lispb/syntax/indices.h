#pragma once

#include <lispb/index.h>

namespace lispb {

class Sources;
class Tokens;
class Syntax;
struct ExpansionTag;

using SourceFileId = Index<Sources>;
using TokenId = Index<Tokens>;
using FormId = Index<Syntax>;
using ExpansionId = Index<ExpansionTag>;

}
