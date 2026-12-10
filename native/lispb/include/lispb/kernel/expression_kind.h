#pragma once

#include <cstdint>
namespace lispb::kernel {

enum class ExpressionKind : std::uint8_t { reference, integer, literal, constant, binary };

}
