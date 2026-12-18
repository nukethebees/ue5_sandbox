#pragma once

#include "cpp_export.h"

#include <lispb/error_or.h>
#include <lispb/schema/soa_types.h>

namespace lispb {
class TypeGraph;
}

namespace lispb::detail {

auto resolve_cpp_export(Diagnostics& diagnostics,
                        TypeGraph const& graph,
                        cpp::Requests requests,
                        cpp::CppTypes& types) -> ErrorOr<cpp::CppExport>;

} // namespace lispb::detail
