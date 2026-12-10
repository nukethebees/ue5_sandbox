#pragma once

#include <cstdint>
namespace lispb::slate {

enum class ValueKind : std::uint8_t {
    none,
    number,
    integer,
    single,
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
