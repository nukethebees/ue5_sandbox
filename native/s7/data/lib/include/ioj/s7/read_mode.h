#pragma once

#include <cstdint>

namespace ioj::s7 {
enum class ReadMode : std::uint8_t { Create, Override, Snapshot };
}
