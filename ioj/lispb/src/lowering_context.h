#pragma once
#include "cpp_export.h"

#include <lispb/cpp/indices.h>
#include <lispb/indices.h>
#include <lispb/schema_indices.h>

#include <string>
#include <vector>

namespace lispb {
class SemanticModel;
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
    SemanticModel const& semantic;
    HeaderId header;
    CppExport output;
    std::vector<TypeId> required;

    auto spelling(TypeId type) const -> std::string;
    auto resolve(TypeExpression expression) -> CppTypeId;
    auto text(StringId value) const -> std::string;
};

} // namespace lispb::cpp::detail
