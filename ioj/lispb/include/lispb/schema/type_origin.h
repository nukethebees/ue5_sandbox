#pragma once

#include <cstdint>

namespace lispb::schema {
enum class TypeOrigin : std::uint8_t { declaration, mapped, cpp_spelling };
}
