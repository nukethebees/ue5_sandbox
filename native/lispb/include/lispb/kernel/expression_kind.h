#pragma once

#include <cstdint>
namespace lispb::kernel {

enum class ExpressionKind : std::uint8_t { reference, integer, float32, float64, constant, binary };

}
