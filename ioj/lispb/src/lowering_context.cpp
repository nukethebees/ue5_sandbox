#include "lowering_context.h"

#include <lispb/cpp/cpp_ir.h>
#include <lispb/cpp/cpp_types.h>
#include <lispb/cpp/indices.h>
#include <lispb/indices.h>
#include <lispb/strings.h>
#include <lispb/type_id.h>

#include <string>

namespace lispb::cpp::detail {

auto LoweringContext::spelling(TypeId type) const -> std::string {
    return std::string{ir.types.spelling(output.representation(type).type)};
}

auto LoweringContext::resolve(TypeId type) -> CppTypeId {
    if (output.owner(type) != HeaderId{}) {
        required.push_back(type);
    }

    return output.lower_type(ir.types, type, header);
}

auto LoweringContext::text(StringId value) const -> std::string {
    return std::string{ir.strings.view(value)};
}

}
