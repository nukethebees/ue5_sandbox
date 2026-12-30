#pragma once

#include <ioj/ui/types.h>
#include <ioj/virtual_array.h>

#include <cstdint>

namespace ioj::ui::radar {
enum class Glyph : std::uint8_t {
    Player,
    Fighter,
    CapitalShip,
    Turret,
    Missile,
    Waypoint,
    Unknown,
};

enum class ContactFlags : std::uint8_t {
    None = 0,
    Selected = 1 << 0,
};

struct Instance {
    Vector3f radar_position{};
    float size_scale{1.0f};
    std::uint32_t packed_color{0xffffffffu};
    std::uint32_t packed_glyph_and_flags{};
};

struct Frame {
    VirtualArray<Instance> instances;
    float combat_display_radius{0.45f};
    float tactical_display_radius{0.8f};
};

auto pack_color(Color4f color) noexcept -> std::uint32_t;
auto pack_display(Glyph glyph, ContactFlags flags, float heading_radians = 0.0f) noexcept
    -> std::uint32_t;
}
