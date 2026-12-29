#pragma once

#include <cstdint>

namespace ioj {
enum class CompletionIndicatorState : std::uint8_t { Incomplete, Completed, ParAchieved };
}
