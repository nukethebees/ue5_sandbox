#pragma once

#include <cstdint>

namespace lispb::cpp {

enum class FunctionTrailingReturnPlacement : std::uint8_t {
    same_line,
    next_line,
};

} // namespace lispb::cpp
