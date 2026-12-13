#pragma once

#include <cstdint>

namespace lispb::cpp {

enum class EnvironmentKind : std::uint8_t {
    global,
    namespace_,
    record,
    function,
    block,
    template_,
    external,
};

}
