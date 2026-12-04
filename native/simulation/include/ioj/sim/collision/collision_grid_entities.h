#pragma once
#include <ioj/sim/capital_ships/capital_entity_data.h>
#include <ioj/sim/entities/health_table.h>
#include <ioj/sim/entities/motion_table.h>
#include <ioj/sim/fighters/fighter_entity_data.h>
#include <ioj/sim/player/player_spatial_data.h>
#include <ioj/sim/repair_craft/repair_craft_entity_data.h>
#include <ioj/sim/spinners/spinner_entity_data.h>
#include <ioj/sim/turrets/turret_entity_data.h>

#include <optional>

namespace ioj::sim::collision {
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-optional-member"
#endif
struct CollisionGridEntities {
    CapitalEntityData::CompactConstView capitals;
    FighterEntityData::CompactConstView fighters;
    TurretEntityData::CompactConstView turrets;
    SpinnerEntityData::CompactConstView spinners;
    HealthTable const& health;
    LocationTable const& locations;
    std::optional<PlayerSpatialData> player{};
    RepairCraftEntityData::CompactConstView repair_craft{};
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
}
