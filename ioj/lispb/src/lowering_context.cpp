#include "lowering_context.h"

#include <lispb/cpp/cpp_ir.h>
#include <lispb/cpp/cpp_types.h>
#include <lispb/cpp/indices.h>
#include <lispb/indices.h>
#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/type_graph.h>
#include <lispb/strings.h>

#include <cassert>
#include <optional>
#include <string>

namespace lispb::cpp::detail {

auto LoweringContext::spelling(TypeId type) const -> std::string {
    return std::string{ir.types.spelling(output.representations.at(type).type)};
}

auto LoweringContext::resolve(TypeExpression expression, Use use) const -> CppTypeId {
    return output.lower_type(ir.types, expression, header, use);
}

auto LoweringContext::text(StringId value) const -> std::string {
    return std::string{ir.strings.view(value)};
}

auto LoweringContext::optional_text(std::optional<StringId> value) const
    -> std::optional<std::string> {
    return value ? std::optional{text(*value)} : std::nullopt;
}

}
