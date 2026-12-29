#pragma once

#include <cstdint>

namespace ioj {
enum class LevelProgressState : std::uint8_t { NotAttempted, Attempted, Completed };
}
