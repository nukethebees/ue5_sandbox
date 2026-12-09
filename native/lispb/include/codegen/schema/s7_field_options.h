#pragma once

#include <codegen/schema/s7_field_flags.h>
#include <lispb/indices.h>

#include <optional>

namespace lispb::codegen {
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-optional-member"
#endif
struct S7FieldOptions {
    std::optional<StringId> name;
    StringId default_expression;
    StringId minimum;
    StringId maximum;
    S7FieldFlags flags;
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
}
