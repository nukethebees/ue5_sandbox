#pragma once

#include <cstdint>

namespace lispb {
enum class TypeOrigin : std::uint8_t { declaration, mapped, cpp_spelling };
}
