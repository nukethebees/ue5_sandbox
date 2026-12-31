#pragma once

#include "ioj/s7/record_schema.h"
#include "ioj/settings/geometry_shapes.h"
#include <ioj/virtual_array.h>

#include <array>
#include <string_view>
namespace ioj::settings {
struct EntityGeometry {
    static constexpr std::array<std::string_view, 12> member_names{"player_ship",
                                                                   "capital_ship",
                                                                   "fighter",
                                                                   "turret",
                                                                   "missile",
                                                                   "mine",
                                                                   "fighter_launch_points",
                                                                   "fighter_fire_point_distance",
                                                                   "player_body",
                                                                   "player_left_socket",
                                                                   "player_middle_socket",
                                                                   "player_right_socket"};
    bool operator==(EntityGeometry const&) const = default;
    MeshBounds player_ship{};
    MeshBounds capital_ship{};
    MeshBounds fighter{};
    MeshBounds turret{};
    MeshBounds missile{};
    MeshBounds mine{};
    VirtualArray<ioj::settings::FighterLaunchPoint> fighter_launch_points{};
    float fighter_fire_point_distance{0.0f};
    AttachmentTransform player_body{};
    AttachmentTransform player_left_socket{};
    AttachmentTransform player_middle_socket{};
    AttachmentTransform player_right_socket{};
};
} // namespace ioj::settings
namespace ioj::s7 {
template <>
struct RecordSchema<settings::EntityGeometry> {
    static constexpr std::string_view tag{"entity-geometry"};
    static constexpr std::array<std::string_view, 12> field_names{"player-ship",
                                                                  "capital-ship",
                                                                  "fighter",
                                                                  "turret",
                                                                  "missile",
                                                                  "mine",
                                                                  "fighter-launch-points",
                                                                  "fighter-fire-point-distance",
                                                                  "player-body",
                                                                  "player-left-socket",
                                                                  "player-middle-socket",
                                                                  "player-right-socket"};
};
} // namespace ioj::s7
