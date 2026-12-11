#pragma once

#include <ioj/enum_array.h>
#include <ioj/sim/entities/entity_id.h>
#include <ioj/sim/entities/health_table.h>
#include <ioj/sim/entities/motion_table.h>
#include <ioj/sim/infrastructure/entity.h>

#include <span>

namespace ioj::sim::collision {
struct CollisionGridEntities {
    HealthTable const& health;
    LocationTable const& locations;
    OrientationTable const& orientations;
    EnumArray<std::span<EntityId const>, EntityType> ids{};
    std::span<InfrastructureEntity const> power_nodes{};
    std::span<InfrastructureEntity const> resource_buildings{};
};
}
