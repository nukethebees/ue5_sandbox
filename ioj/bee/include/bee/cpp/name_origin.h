#pragma once

#include <cstdint>

namespace bee::cpp {

enum class NameOrigin : std::uint8_t {
    enclosing,
    global,
};

}
