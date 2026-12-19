#pragma once

#include <lispb/index.h>

namespace lispb::cpp {

class CppTypes;
struct ExternalDeclarationTag;

namespace ir {
struct Functions;
struct Parameters;
}

using CppTypeId = Index<CppTypes>;
using ExternalDeclarationId = Index<ExternalDeclarationTag>;
using FunctionId = Index<ir::Functions>;
using FunctionParameterId = Index<ir::Parameters>;

} // namespace lispb::cpp
