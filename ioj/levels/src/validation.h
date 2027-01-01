#pragma once

#include <ioj/levels/identifiers.h>
#include <ioj/levels/level_definition.h>
#include <ioj/linear_set.h>

#include <span>

namespace ioj::levels::detail {

using IdSet = LinearSet<EntityId>;
void validate_entities(std::span<EntitySpawnDefinition const> entities,
                       EntityId const& player_entity_id,
                       IdSet& entity_ids);
void validate_camera(LevelCameraDefinition const& camera, IdSet const& entity_ids);
auto validate_collision_grid(sim::OverlapResponseConfig const& grid) -> sim::ValidCollisionGridSpec;
}
