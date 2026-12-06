#pragma once

#include <ioj/enum_array.h>
#include <ioj/sim/entities/entity_type.h>

#include <cstdint>

namespace ioj::sim::tasks {
inline constexpr double aggression_points_per_kill_point{100.};

inline constexpr auto kill_points{[] {
    EnumArray<std::int64_t, EntityType> points;
    points[EntityType::CapitalShip] = 8;
    points[EntityType::Turret] = 3;
    points[EntityType::PlayerShip] = 2;
    points[EntityType::Fighter] = 1;
    points[EntityType::TubeSpinner] = 0;
    points[EntityType::RepairCraft] = 2;
    points[EntityType::PowerNode] = 6;
    points[EntityType::PointsFactory] = 12;
    points[EntityType::ResourceBuilding] = 8;
    points[EntityType::Transport] = 4;
    points[EntityType::MissilePlatform] = 6;
    return points;
}()};
}
