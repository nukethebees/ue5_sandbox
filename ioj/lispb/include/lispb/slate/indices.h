#pragma once

#include <lispb/index.h>

namespace lispb::slate {

struct Declarations;
struct Functions;

using DeclarationId = lispb::Index<Declarations>;
using FunctionId = lispb::Index<Functions>;

}
