#pragma once
#include "cpp_export.h"
#include "type_layouts.h"
#include <ioj/string_view.h>

#include <bee/cpp/indices.h>
#include <bee/indices.h>
#include <bee/type_id.h>

namespace bee {
class TypeGraph;
}

namespace bee::cpp {
class CppIR;
}

namespace bee::cpp::detail {

struct LoweringContext {
    CppIR& ir;
    Diagnostics& diagnostics;
    TypeGraph const& graph;
    HeaderId header;
    CppExport output;
    TypeLayouts layouts;

    auto spelling(TypeId type) const -> ioj::StringView;
    auto resolve(TypeId type) -> CppTypeId;
    auto text(StringId value) const -> ioj::StringView;
};

} // namespace bee::cpp::detail
