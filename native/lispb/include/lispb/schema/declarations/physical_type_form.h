#pragma once

#include <cstdint>

namespace lispb {

enum class PhysicalTypeForm : std::uint8_t {
    value,
    object_pointer,
    lvalue_reference,
    rvalue_reference,
    unsupported
};

} // namespace lispb
