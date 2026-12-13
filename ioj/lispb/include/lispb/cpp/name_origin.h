#pragma once

#include <cstdint>

namespace lispb::cpp {

enum class NameOrigin : std::uint8_t {
    enclosing,
    global,
};

}
