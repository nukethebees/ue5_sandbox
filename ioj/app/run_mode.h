#pragma once

#include <cstdint>

namespace ioj {
enum class RunMode : std::uint8_t { Play, ExitWhenReady, Benchmark };
}
