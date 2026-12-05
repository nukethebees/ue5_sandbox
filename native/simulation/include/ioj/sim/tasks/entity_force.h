#pragma once

#include <ioj/enum_array.h>
#include <ioj/sim/entities/entity_type.h>

#include <cstdint>

namespace ioj::sim::tasks {
inline constexpr auto entity_force{[] {
    EnumArray<std::uint32_t, EntityType> force;
    force[EntityType::CapitalShip] = 16;
    force[EntityType::Turret] = 4;
    force[EntityType::PlayerShip] = 8;
    force[EntityType::Fighter] = 1;
    force[EntityType::TubeSpinner] = 1;
    force[EntityType::RepairCraft] = 1;
    force[EntityType::PowerNode] = 4;
    force[EntityType::PointsFactory] = 8;
    force[EntityType::ResourceBuilding] = 4;
    force[EntityType::Transport] = 2;
    force[EntityType::MissilePlatform] = 6;
    return force;
}()};
}
