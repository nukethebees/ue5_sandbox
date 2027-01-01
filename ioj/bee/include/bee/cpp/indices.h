#pragma once

#include <ioj/index.h>

namespace bee::cpp {

class CppTypes;
struct ExternalDeclarationTag;

namespace ir {
struct Functions;
struct Parameters;
}

using CppTypeId = ioj::Index<CppTypes>;
using ExternalDeclarationId = ioj::Index<ExternalDeclarationTag>;
using FunctionId = ioj::Index<ir::Functions>;
using FunctionParameterId = ioj::Index<ir::Parameters>;

} // namespace bee::cpp
