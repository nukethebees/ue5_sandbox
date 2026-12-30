#pragma once

#include <ioj/index_span.h>
#include <ioj/virtual_array.h>

#include <lispb/cpp/indices.h>

#include <optional>

namespace lispb::cpp::ir {

struct InitializerExprs {
    ioj::VirtualArray<std::optional<CppTypeId>> type;
    ioj::VirtualArray<ioj::IndexSpan> elements;
};

} // namespace lispb::cpp::ir
