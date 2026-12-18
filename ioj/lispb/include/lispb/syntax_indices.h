#pragma once

#include <lispb/index.h>

namespace lispb {

class Sources;
class Tokens;
class Forms;
class MacroExpansions;

using SourceFileId = Index<Sources>;
using TokenId = Index<Tokens>;
using FormId = Index<Forms>;
using ExpansionId = Index<MacroExpansions>;

}
