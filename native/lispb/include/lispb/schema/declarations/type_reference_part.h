#pragma once

#include <cstdint>

namespace lispb {

enum class TypeReferencePart : std::uint8_t {
    direct,
    relationship,
    enum_accessor,
    return_type,
    parameter,
    trailing_return
};

} // namespace lispb
