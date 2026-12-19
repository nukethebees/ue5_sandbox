#pragma once

#include <cstdint>

namespace ioj {
enum class GameSettingDevice : std::uint8_t {
    Shared,
    KeyboardMouse,
    Controller,
};
} // namespace ioj
