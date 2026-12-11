#pragma once

#include <cstdint>
namespace lispb::slate {

enum class ValueKind : std::uint8_t {
    none,
    float64,
    integer,
    float32,
    boolean,
    text,
    localized_text,
    symbol,
    callback,
    method,
    uobject,
    margin
};

}
