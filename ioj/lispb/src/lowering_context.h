#pragma once
#include "cpp_export.h"

#include <lispb/cpp/indices.h>
#include <lispb/declaration_indices.h>
#include <lispb/indices.h>
#include <lispb/schema_indices.h>

#include <optional>
#include <string>
#include <string_view>

namespace lispb {
class TypeGraph;
class SemanticModel;
}

namespace lispb::cpp {
class CppIR;
}

namespace lispb::cpp::detail {

struct LoweringContext {
    CppIR& ir;
    Diagnostics& diagnostics;
    TypeGraph const& types;
    SemanticModel const& semantics;
    HeaderId header;
    CppExport output;

    auto spelling(TypeId type) const -> std::string;
    auto resolve(TypeExpression expression, Use use = Use::ordinary) const -> CppTypeId;
    auto text(StringId value) const -> std::string;

    auto optional_text(std::optional<StringId> value) const -> std::optional<std::string>;
};

} // namespace lispb::cpp::detail
