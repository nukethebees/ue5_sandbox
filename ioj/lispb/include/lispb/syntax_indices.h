#pragma once

#include <ioj/index.h>
#include <ioj/index_span.h>

#include <lispb/form_id.h>

namespace lispb {

class Sources;
class Tokens;
class Forms;
class MacroExpansions;

using SourceFileId = ioj::Index<Sources>;
using ModuleId = SourceFileId;
using TokenId = ioj::Index<Tokens>;
using ExpansionId = ioj::Index<MacroExpansions>;

using FormSpan = ioj::IndexSpan;
using TokenSpan = ioj::IndexSpan;

}
