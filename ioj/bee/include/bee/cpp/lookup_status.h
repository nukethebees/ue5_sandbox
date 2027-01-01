#pragma once

#include <cstdint>

namespace bee::cpp {
enum class LookupStatus : std::uint8_t { found, missing, unknown };
}
