#pragma once

#include <cstdint>

namespace lispb::cpp {

enum class FunctionReceiver : std::uint8_t {
    unqualified,
    const_,
    lvalue,
    const_lvalue,
    const_rvalue,
    static_
};

}
