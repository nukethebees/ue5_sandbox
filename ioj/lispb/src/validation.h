#pragma once

#include "cpp_export.h"

#include <lispb/error_or.h>

namespace lispb {
class TypeGraph;
class TypeLayouts;
}

namespace lispb::detail {

auto resolve_cpp_export(Diagnostics& diagnostics,
                        Strings& strings,
                        TypeGraph const& graph,
                        cpp::Requests requests,
                        cpp::CppTypes& types,
                        TypeLayouts& layouts) -> ErrorOr<cpp::CppExport>;

} // namespace lispb::detail
