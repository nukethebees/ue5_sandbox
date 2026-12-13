#pragma once
#include <cstdint>

namespace lispb {
enum class ExprKind : std::uint8_t { invalid, atom, string, list, quote };
}
