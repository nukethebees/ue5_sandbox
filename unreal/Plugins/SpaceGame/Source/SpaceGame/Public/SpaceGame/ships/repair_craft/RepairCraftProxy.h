#pragma once

#include <SpaceGame/ships/fighter/TestFighterProxy.h>

#include "RepairCraftProxy.generated.h"

namespace ioj {
UCLASS(meta = (DisplayName = "Repair Craft Proxy"))
class SPACEGAME_API ARepairCraftProxy : public ATestFighterProxy {
    GENERATED_BODY()

  private:
    auto preview_mesh(USpaceGameLevelConfig const& config) const -> UStaticMesh* override;
};
}
