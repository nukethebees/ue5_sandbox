#include "validation.h"
#include <ioj/require.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>

namespace ioj::levels::detail {
void validate_entities(std::span<EntitySpawnDefinition const> entities,
                       EntityId const& player_entity_id,
                       IdSet& entity_ids) {
    auto const named_count{
        std::ranges::count_if(entities, [](auto const& entity) { return !entity.id.empty(); })};
    entity_ids.reserve(static_cast<std::size_t>(named_count));
    for (auto const& entity : entities) {
        auto const is_player{!player_entity_id.empty() && entity.id == player_entity_id};

        require(entity.id.empty() || entity_ids.insert(entity.id), "Duplicate entity id");

        require(std::ranges::contains(EnumTraits<Team>::values, entity.team),
                "Entity has an invalid team");

        require(std::ranges::contains(EnumTraits<EntityArchetype>::values, entity.archetype),
                "Entity has an invalid archetype");
        require(is_player == (entity.archetype == EntityArchetype::PlayerFighter),
                "Entity has an archetype incompatible with its player role");

        auto const placement_is_finite{
            is_finite(entity.position) && std::isfinite(entity.rotation.pitch) &&
            std::isfinite(entity.rotation.yaw) && std::isfinite(entity.rotation.roll)};
        require(placement_is_finite, "Entity has a non-finite position or rotation");
        require(!(is_player && entity.spawn_time_seconds != 0.0),
                "The player entity must spawn at time zero");

        require(!(entity.health && entity.archetype == EntityArchetype::Fighter),
                "Fighters use the configured fighter health");
        require(!(entity.laser_damage && entity.archetype != EntityArchetype::StaticTurret),
                "Laser damage overrides require a static turret");
        require(!(entity.archetype != EntityArchetype::CapitalShip &&
                  (entity.initial_spawn_delay || entity.spawn_cooldown)),
                "Fighter spawn overrides require a capital ship");
    }

    require(player_entity_id.empty() || entity_ids.contains(player_entity_id),
            "Unknown player entity");
}
}
