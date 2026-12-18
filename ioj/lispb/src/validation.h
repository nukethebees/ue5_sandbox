#pragma once

#include "cpp_export.h"

#include <lispb/error_or.h>
#include <lispb/soa_types.h>

namespace lispb {
class TypeGraph;
class SemanticModel;
}

namespace lispb::detail {

auto resolve_cpp_export(Diagnostics& diagnostics,
                        TypeGraph const& graph,
                        SemanticModel const& semantics,
                        cpp::Requests requests,
                        cpp::CppTypes& types) -> ErrorOr<cpp::CppExport>;

} // namespace lispb::detail
