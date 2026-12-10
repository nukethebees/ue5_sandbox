#pragma once

#include <cstdint>

namespace lispb::cpp {

enum class FunctionReceiver : std::uint8_t {
    unqualified,
    const_,
    lvalue,
    const_lvalue,
    rvalue,
    const_rvalue,
    static_
};

}
