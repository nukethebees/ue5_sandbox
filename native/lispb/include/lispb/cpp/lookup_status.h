#pragma once

#include <cstdint>

namespace lispb::cpp {
enum class LookupStatus : std::uint8_t { found, missing, unknown };
}
