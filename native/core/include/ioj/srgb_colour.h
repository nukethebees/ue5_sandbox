#pragma once

#include <cstdint>

namespace ioj {
struct SrgbColour {
    constexpr auto operator==(SrgbColour const&) const -> bool = default;

    std::uint8_t r{};
    std::uint8_t g{};
    std::uint8_t b{};
    std::uint8_t a{255};
};
}
