#pragma once

#include <ioj/index.h>

namespace lispb {

class Strings;
class Diagnostics;

using StringId = ioj::Index<Strings, 0>;
using DiagnosticId = ioj::Index<Diagnostics>;

}
