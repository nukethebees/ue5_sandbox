#include "lowering_context.h"

#include <ioj/strings.h>

#include <lispb/cpp/cpp_ir.h>
#include <lispb/cpp/cpp_types.h>
#include <lispb/cpp/indices.h>
#include <lispb/indices.h>
#include <lispb/type_id.h>

#include <string>

namespace lispb::cpp::detail {

auto LoweringContext::spelling(TypeId type) const -> std::string {
    ioj::StringDecodeBuffer buffer;
    return std::string{ir.types.spelling(output.representation(type).type, buffer)};
}

auto LoweringContext::resolve(TypeId type) -> CppTypeId {
    return output.lower_type(ir.types, type, header);
}

auto LoweringContext::text(StringId value) const -> std::string {
    ioj::StringDecodeBuffer buffer;
    return std::string{ir.strings.view(value, buffer)};
}

}
