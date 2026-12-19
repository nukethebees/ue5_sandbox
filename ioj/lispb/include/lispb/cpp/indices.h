#pragma once

#include <lispb/index.h>

namespace lispb::cpp {

class CppTypes;
struct ExternalDeclarationTag;

namespace ir {
struct Functions;
struct Parameters;
struct MemberInitializers;
}

// Zero denotes an absent type; live IDs are one-based indices into their owning CppTypes store.
using CppTypeId = Index<CppTypes>;
using ExternalDeclarationId = Index<ExternalDeclarationTag>;
using FunctionId = Index<ir::Functions>;
using FunctionParameterId = Index<ir::Parameters>;
using MemberInitializerId = Index<ir::MemberInitializers>;

} // namespace lispb::cpp
