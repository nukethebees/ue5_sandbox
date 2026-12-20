#pragma once
#if WITH_EDITOR
#include <ioj/enum_array.h>
#include <ioj/sim/collision/entity_aabbs.h>
#include <ioj/sim/entities/entity_type.h>
#include <SpaceGameSimulation/levels/LevelStartErrors.h>

#include <expected>

class UStaticMesh;

namespace ioj {
using FEntityBoundsExtractionResult = std::expected<sim::EntityAABBs, FLevelStartErrors>;

using EntityMeshes = EnumArray<UStaticMesh const*, sim::EntityType>;

SPACEGAME_API auto extract_entity_bounds(EntityMeshes const& meshes)
    -> FEntityBoundsExtractionResult;
}
#endif
