#pragma once

#include <ioj/presentation/level_init.h>
#include <ioj/settings/presentation.h>
#include <SpaceGamePresentation/presentation/LevelActorSettings.h>
#include <SpaceGamePresentation/presentation/LevelPresentationSettings.h>

#include <CoreMinimal.h>
#include <Engine/DataAsset.h>
#include <Templates/SubclassOf.h>

#include "SpaceGameLevelConfig.generated.h"

class UStaticMesh;
namespace ioj {
class ATestSpaceShip;
class USpaceGameLevelConfig;

namespace s7_level_config {
inline constexpr TCHAR canonical_object_path[]{
    TEXT("/SpaceGame/Levels/DA_GameRuntimeLevelConfig.DA_GameRuntimeLevelConfig")};
SPACEGAME_API auto load_canonical() -> USpaceGameLevelConfig*;
}

UCLASS(BlueprintType)
class SPACEGAME_API USpaceGameLevelConfig : public UDataAsset {
    GENERATED_BODY()
  public:
    auto get_visual_config(presentation::LevelPresentationSetup const& setup) const
        -> FLevelVisualConfig {
        return {laser_projectiles,
                capital_ships,
                fighters,
                turrets,
                entity_overlay,
                setup.presentation,
                setup.health_maximums,
                setup.laser_reserve,
                mine_mesh,
                missile_mesh};
    }
    [[nodiscard]] auto is_valid(bool require_presentation = true) const noexcept -> bool;
    void get_validation_errors(TArray<FString>& errors,
                               bool require_presentation = true,
                               settings::Presentation const& presentation = {}) const;

    UPROPERTY(EditAnywhere, Category = "Level")
    TSubclassOf<ATestSpaceShip> player_ship_class{nullptr};

    UPROPERTY(EditAnywhere, Category = "Level")
    FLaserProjectileConfig laser_projectiles;

    UPROPERTY(EditAnywhere, Category = "Level")
    TObjectPtr<UStaticMesh> mine_mesh;

    UPROPERTY(EditAnywhere, Category = "Level")
    TObjectPtr<UStaticMesh> missile_mesh;

    UPROPERTY(EditAnywhere, Category = "Level")
    FCapitalShipConfig capital_ships;

    UPROPERTY(EditAnywhere, Category = "Level")
    FFighterConfig fighters;

    UPROPERTY(EditAnywhere, Category = "Level")
    FTurretConfig turrets;

    UPROPERTY(EditAnywhere, Category = "Presentation", meta = (ShowOnlyInnerProperties))
    FEntityOverlaySettings entity_overlay;
};

} // namespace ioj
