#pragma once

#include <cstdint>

namespace ioj {
enum class SettingControlKind : std::uint8_t {
    Toggle,
    FloatRange,
    IntegerRange,
    Custom,
};
} // namespace ioj
