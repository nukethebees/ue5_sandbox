#pragma once

#include <ioj/index_span.h>
#include <ioj/virtual_array.h>

#include <bee/cpp/indices.h>

#include <optional>

namespace bee::cpp::ir {

struct InitializerExprs {
    ioj::VirtualArray<std::optional<CppTypeId>> type;
    ioj::VirtualArray<ioj::IndexSpan> elements;
};

} // namespace bee::cpp::ir
