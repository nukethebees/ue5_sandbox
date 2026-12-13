#pragma once

#include <cstdint>

namespace lispb::cpp {

enum class FunctionRequiresPlacement : std::uint8_t {
    trailing_next_line,
    trailing_same_line,
    before_signature,
};

} // namespace lispb::cpp
