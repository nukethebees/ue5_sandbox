#include "lowering_context.h"

#include <ioj/string_view.h>
#include <ioj/strings.h>

#include <lispb/cpp/cpp_ir.h>
#include <lispb/cpp/cpp_types.h>
#include <lispb/cpp/indices.h>
#include <lispb/indices.h>
#include <lispb/type_id.h>

namespace lispb::cpp::detail {

auto LoweringContext::spelling(TypeId type) const -> ioj::StringView {
    return ir.types.spelling(output.representation(type).type);
}

auto LoweringContext::resolve(TypeId type) -> CppTypeId {
    return output.lower_type(ir.types, type, header);
}

auto LoweringContext::text(StringId value) const -> ioj::StringView {
    return ir.strings.view(value);
}

}
