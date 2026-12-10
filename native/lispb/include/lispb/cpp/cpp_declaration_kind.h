#pragma once
#include <cstdint>

namespace lispb::cpp {
enum class CppDeclarationKind : std::uint8_t {
    environment = 0,
    function = 1,
    parameter = 2,
    type_parameter = 3,
    value_parameter = 4,
    external = 5,
    node_begin = 32,
};
}
