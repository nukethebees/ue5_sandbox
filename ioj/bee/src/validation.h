#pragma once

#include "cpp_export.h"
#include <ioj/strings.h>

#include <bee/error_or.h>

namespace bee {
class TypeGraph;
class TypeLayouts;
}

namespace bee::detail {

auto resolve_cpp_export(Diagnostics& diagnostics,
                        ioj::Strings& strings,
                        TypeGraph const& graph,
                        cpp::Requests requests,
                        cpp::CppTypes& types,
                        TypeLayouts& layouts) -> ErrorOr<cpp::CppExport>;

} // namespace bee::detail
