#pragma once
#include "cpp_export.h"

#include <lispb/cpp/indices.h>
#include <lispb/indices.h>
#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/declarations/module_handle.h>
#include <lispb/schema/indices.h>

#include <optional>
#include <string>
#include <string_view>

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
    TypeGraph const& semantic;
    ModuleHandle module;
    CppExport output;

    auto resolve(TypeExpression expression, Use use = Use::ordinary) const -> CppTypeId;
    auto text(StringId value) const -> std::string;

    auto optional_text(std::optional<StringId> value) const -> std::optional<std::string>;
};

} // namespace lispb::cpp::detail
