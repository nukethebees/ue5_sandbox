#pragma once

#include <lispb/index.h>

namespace lispb {

class Strings;
class Diagnostics;

using StringId = Index<Strings, 0>;
using DiagnosticId = Index<Diagnostics>;

}
