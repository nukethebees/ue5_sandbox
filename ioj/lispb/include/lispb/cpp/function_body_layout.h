#pragma once

#include <cstdint>

namespace lispb::cpp {

enum class FunctionBodyLayout : std::uint8_t {
    expanded,
    compact,
};

} // namespace lispb::cpp
