#pragma once

#include <codegen/schema/s7_field_flags.h>
#include <codegen/schema/schema_initializer.h>
#include <lispb/indices.h>
#include <lispb/signed_magnitude.h>

#include <optional>

namespace lispb::codegen {
enum class BoundKind : std::uint8_t { absent, integer, floating };

struct S7Bound {
    auto operator==(S7Bound const&) const -> bool = default;

    BoundKind kind{};
    SignedMagnitude integer{};
    double floating{};
};

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-optional-member"
#endif
struct S7FieldOptions {
    std::optional<StringId> name;
    SchemaInitializer default_expression;
    S7Bound minimum;
    S7Bound maximum;
    S7FieldFlags flags;
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
}
