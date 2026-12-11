#pragma once
#include <cstdint>

namespace ioj::sim {
enum class EntityFrameChangeKind : std::uint8_t { Spawn, RemoveSwap, Move };

} // namespace ioj::sim
