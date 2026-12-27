#pragma once

#include <cstdint>

namespace ioj {
enum class GameSettingCategory : std::uint8_t {
    Gameplay,
    Audio,
    Controls,
    Accessibility,
};
} // namespace ioj
