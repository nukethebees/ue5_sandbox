#include "lowering_context.h"

#include <lispb/cpp/cpp_ir.h>
#include <lispb/cpp/cpp_types.h>
#include <lispb/cpp/indices.h>
#include <lispb/declaration_indices.h>
#include <lispb/indices.h>
#include <lispb/strings.h>
#include <lispb/type_graph.h>

#include <cassert>
#include <string>

namespace lispb::cpp::detail {

auto LoweringContext::spelling(TypeId type) const -> std::string {
    return std::string{ir.types.spelling(output.representations.at(type).type)};
}

auto LoweringContext::resolve(TypeExpression expression) const -> CppTypeId {
    return output.lower_type(ir.types, expression, header);
}

auto LoweringContext::text(StringId value) const -> std::string {
    return std::string{ir.strings.view(value)};
}

}
