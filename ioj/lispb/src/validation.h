#pragma once

#include "cpp_export.h"

#include <lispb/error_or.h>
#include <lispb/schema/declarations/manifest.h>
#include <lispb/schema/record_types.h>
#include <lispb/schema/soa_types.h>

namespace lispb {
class TypeGraph;
}

namespace lispb::detail {

auto resolve_cpp_export(Diagnostics& diagnostics,
                        Manifest const& manifest,
                        TypeGraph const& graph,
                        cpp::CppTypes& types) -> ErrorOr<cpp::CppExport>;

} // namespace lispb::detail
