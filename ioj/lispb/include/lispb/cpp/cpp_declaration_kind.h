#pragma once
#include <cstdint>

namespace lispb::cpp {
enum class CppDeclarationKind : std::uint8_t {
    environment = 0,
    function = 1,
    parameter = 2,
    external = 3,
    node_begin = 32,
};
}
