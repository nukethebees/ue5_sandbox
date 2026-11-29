#pragma once

#include <codegen/schema/s7_field_flags.h>
#include <lispb/indices.h>

#include <optional>

namespace lispb::codegen {
struct S7FieldOptions {
    std::optional<StringId> name;
    StringId minimum;
    StringId maximum;
    S7FieldFlags flags;
};
}
