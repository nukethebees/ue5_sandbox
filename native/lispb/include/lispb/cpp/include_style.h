#pragma once

#include <cstdint>

namespace lispb::cpp {

enum class IncludeStyle : std::uint8_t {
    inferred,
    quoted,
    system,
};

}
