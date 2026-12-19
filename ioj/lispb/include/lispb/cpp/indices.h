#pragma once

#include <lispb/index.h>

#include <cstdint>
#include <limits>

namespace lispb::cpp {

class CppTypes;
struct ExternalDeclarationTag;

namespace ir {
struct Functions;
struct Parameters;
}

using CppTypeId = Index<CppTypes, std::numeric_limits<std::uint32_t>::max()>;
using ExternalDeclarationId = Index<ExternalDeclarationTag>;
using FunctionId = Index<ir::Functions>;
using FunctionParameterId = Index<ir::Parameters>;

} // namespace lispb::cpp
