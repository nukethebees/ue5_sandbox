#pragma once
#include <cstdint>

namespace lispb {
enum class SExprKind : std::uint8_t { invalid, atom, string, list, quote };
}
