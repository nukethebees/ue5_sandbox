#pragma once

#include <cstdint>

namespace ioj::s7 {
enum class NodeKind : std::uint8_t {
    List,
    Vector,
    Symbol,
    Keyword,
    String,
    Boolean,
    Integer,
    Ratio,
    Real
};
}
