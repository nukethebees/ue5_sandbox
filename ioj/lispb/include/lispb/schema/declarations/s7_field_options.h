#pragma once

#include <lispb/schema/declarations/s7_field_flags.h>
#include <lispb/signed_magnitude.h>

namespace lispb {
enum class BoundKind : std::uint8_t { absent, integer, float64 };

struct S7Bound {
    auto operator==(S7Bound const&) const -> bool = default;

    BoundKind kind{};
    SignedMagnitude integer{};
    double float64{};
};

struct S7FieldOptions {
    S7Bound minimum;
    S7Bound maximum;
    S7FieldFlags flags;
};
}
