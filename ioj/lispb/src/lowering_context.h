#pragma once
#include "cpp_export.h"
#include "type_layouts.h"
#include <ioj/string_view.h>

#include <lispb/cpp/indices.h>
#include <lispb/indices.h>
#include <lispb/type_id.h>

namespace lispb {
class TypeGraph;
}

namespace lispb::cpp {
class CppIR;
}

namespace lispb::cpp::detail {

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

} // namespace lispb::cpp::detail
