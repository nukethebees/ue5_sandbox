#pragma once
#include "cpp_export.h"
#include "type_layouts.h"

#include <lispb/cpp/indices.h>
#include <lispb/indices.h>
#include <lispb/type_id.h>

#include <string>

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

    auto spelling(TypeId type) const -> std::string;
    auto resolve(TypeId type) -> CppTypeId;
    auto text(StringId value) const -> std::string;
};

} // namespace lispb::cpp::detail
