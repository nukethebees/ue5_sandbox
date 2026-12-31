#pragma once

#include <ioj/levels/identifiers.h>
#include <ioj/levels/level_definition.h>

#include <unordered_set>

namespace ioj::levels::detail {

using IdSet = std::unordered_set<EntityId>;
auto validate_entities(LevelDefinitionComponents const& definition) -> IdSet;
void validate_camera(LevelCameraDefinition const& camera, IdSet const& entity_ids);
auto validate_collision_grid(sim::OverlapResponseConfig const& grid) -> sim::ValidCollisionGridSpec;
}
