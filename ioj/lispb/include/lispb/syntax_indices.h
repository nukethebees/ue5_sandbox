#pragma once

#include <ioj/index_span.h>

#include <lispb/index.h>

namespace lispb {

class Sources;
class Tokens;
class Forms;
class MacroExpansions;

using SourceFileId = Index<Sources>;
using ModuleId = SourceFileId;
using TokenId = Index<Tokens>;
using FormId = Index<Forms>;
using ExpansionId = Index<MacroExpansions>;

using FormSpan = ioj::IndexSpan;
using TokenSpan = ioj::IndexSpan;

}
