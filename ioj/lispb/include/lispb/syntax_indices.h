#pragma once

#include <lispb/index.h>

#include <cstdint>
#include <limits>

namespace lispb {

class Sources;
class Tokens;
class Forms;
class MacroExpansions;

using SourceFileId = Index<Sources, std::numeric_limits<std::uint32_t>::max()>;
using TokenId = Index<Tokens, std::numeric_limits<std::uint32_t>::max()>;
using FormId = Index<Forms, std::numeric_limits<std::uint32_t>::max()>;
using ExpansionId = Index<MacroExpansions, std::numeric_limits<std::uint32_t>::max()>;

}
