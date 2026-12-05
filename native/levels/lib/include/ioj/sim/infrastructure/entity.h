#pragma once

#include <ioj/levels/team.h>
#include <ioj/rotator_types.h>
#include <ioj/sim/entities/entity_id.h>
#include <ioj/sim/infrastructure/power_node_mode.h>
#include <ioj/sim/infrastructure/resource_building_mode.h>

namespace ioj::sim {
struct InfrastructureEntity {
    EntityId id;
    Team team{};
    Rotator3f rotation{};
    PowerNodeMode power_node_mode               : 1 {PowerNodeMode::Generator};
    ResourceBuildingMode resource_building_mode : 1 {ResourceBuildingMode::Consumer};
    float connection_range{};
    float supply_range{};
};
}
