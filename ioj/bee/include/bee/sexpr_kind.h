#pragma once
#include <cstdint>

namespace bee {
enum class SExprKind : std::uint8_t { invalid, atom, string, list, quote };
}
