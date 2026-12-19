#pragma once

#include <lispb/index.h>

#include <cstdint>
#include <limits>

namespace lispb {

class Strings;
class Diagnostics;

using StringId = Index<Strings>;
using DiagnosticId = Index<Diagnostics, std::numeric_limits<std::uint32_t>::max()>;

}
