#pragma once

#include <cstdint>

namespace bee::cpp {

enum class EnvironmentKind : std::uint8_t {
    global,
    namespace_,
    record,
    function,
    block,
    external,
};

}
