#pragma once

#include <lispb/index.h>

namespace slate_codegen::detail {

struct Declarations;
struct Functions;

using DeclarationId = lispb::Index<Declarations>;
using FunctionId = lispb::Index<Functions>;

}
