#pragma once

#include <codegen/schema/s7_field_flags.h>
#include <codegen/schema/schema_initializer.h>
#include <lispb/indices.h>
#include <lispb/signed_magnitude.h>

namespace lispb::codegen {
enum class BoundKind : std::uint8_t { absent, integer, floating };

struct S7Bound {
    auto operator==(S7Bound const&) const -> bool = default;

    BoundKind kind{};
    SignedMagnitude integer{};
    double floating{};
};

struct S7FieldOptions {
    StringId name;
    SchemaInitializer default_expression;
    S7Bound minimum;
    S7Bound maximum;
    S7FieldFlags flags;
};
}
