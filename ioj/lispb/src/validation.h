#pragma once

#include "cpp_export.h"

#include <lispb/error_or.h>
#include <lispb/soa_types.h>

namespace lispb {
class SemanticModel;
class TypeGraph;
}

namespace lispb::detail {

auto resolve_cpp_export(Diagnostics& diagnostics,
                        TypeGraph const& graph,
                        SemanticModel const& semantic,
                        cpp::Requests requests,
                        cpp::CppTypes& types) -> ErrorOr<cpp::CppExport>;

} // namespace lispb::detail
