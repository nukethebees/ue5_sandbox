#include "SpaceGame/ships/repair_craft/RepairCraftProxy.h"

#include <SpaceGame/simulation/SpaceGameLevelConfig.h>

#include <Engine/StaticMesh.h>

namespace ioj {
auto ARepairCraftProxy::preview_mesh(USpaceGameLevelConfig const& config) const -> UStaticMesh* {
    return config.repair_craft.mesh;
}
}
