#pragma once

#include <cstdint>

namespace bee::cpp {

enum class IncludeStyle : std::uint8_t {
    inferred,
    quoted,
    system,
};

}
