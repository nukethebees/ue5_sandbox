#pragma once

#include <array>
#include <cstdint>
#include <span>

namespace ioj::host {
struct MenuVertex {
    float x;
    float y;
    float u;
    float v;
    std::array<std::uint8_t, 4> rgba;
};
using MenuTriangle = std::array<MenuVertex, 3>;

struct MenuFrame {
    std::span<MenuTriangle const> triangles;
    std::span<std::uint8_t const> atlas_rgba;
    int atlas_width{};
    int atlas_height{};
};
}
