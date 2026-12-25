#pragma once

#include <cstdint>

namespace lispb::cpp {

enum class FunctionKind : std::uint8_t {
    ordinary,
    trailing_return,
    constructor,
    explicit_constructor
};

}
