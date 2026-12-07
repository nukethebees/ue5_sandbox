#pragma once

#include <ioj/presentation/level_init.h>
#include <ioj/settings/presentation.h>
#include <SpaceGamePresentation/presentation/LevelActorSettings.h>
#include <SpaceGamePresentation/presentation/LevelPresentationSettings.h>
#include <SpaceGamePresentation/support/DrawDebugConfig.h>

#include <CoreMinimal.h>
#include <Engine/DataAsset.h>
#include <Engine/EngineTypes.h>

#include "SpaceGameLevelConfig.generated.h"

class AActor;
class UMaterialInterface;
class UStaticMesh;
namespace ioj {
class ATestCapitalShipProxy;
class ATestStaticTurretsProxy;
class ATestSpaceShip;
class ASpaceGamePlayerController;
class USpaceGameLevelConfig;

namespace s7_level_config {
inline constexpr TCHAR canonical_package_name[]{
    TEXT("/SpaceGame/Levels/DA_GameRuntimeLevelConfig")};
inline constexpr TCHAR canonical_asset_name[]{TEXT("DA_GameRuntimeLevelConfig")};
inline constexpr TCHAR canonical_object_path[]{
    TEXT("/SpaceGame/Levels/DA_GameRuntimeLevelConfig.DA_GameRuntimeLevelConfig")};
SPACEGAME_API auto load_canonical() -> USpaceGameLevelConfig*;
}

USTRUCT(BlueprintType)
struct SPACEGAME_API FScenarioClassConfig {
    GENERATED_BODY()

    FScenarioClassConfig();

    UPROPERTY(EditAnywhere, Category = "Classes")
    TSubclassOf<ASpaceGamePlayerController> player_controller_class{nullptr};

    UPROPERTY(EditAnywhere, Category = "Classes")
    TSubclassOf<ATestSpaceShip> player_ship_class{nullptr};

    UPROPERTY(EditAnywhere, Category = "Classes")
    TSubclassOf<ATestCapitalShipProxy> capital_ship_proxy_class{nullptr};

    UPROPERTY(EditAnywhere, Category = "Classes")
    TSubclassOf<ATestStaticTurretsProxy> static_turret_proxy_class{nullptr};
};

USTRUCT(BlueprintType)
struct SPACEGAME_API FCollisionGridConfig {
    GENERATED_BODY()

    FCollisionGridConfig();

    [[nodiscard]] auto is_valid() const noexcept -> bool;

    UPROPERTY(EditAnywhere, Category = "Collision|Static Geometry")
    TArray<TSubclassOf<AActor>> harvested_collision_actor_classes;

    UPROPERTY(EditAnywhere, Category = "Collision|Static Geometry")
    TArray<TSubclassOf<AActor>> omitted_collision_actor_classes;
};

UCLASS(BlueprintType)
class SPACEGAME_API USpaceGameLevelConfig : public UDataAsset {
    GENERATED_BODY()
  public:
    USpaceGameLevelConfig();

    auto get_visual_config(presentation::LevelPresentationSetup const& setup) const
        -> FLevelVisualConfig {
        return {laser_projectiles,
                capital_ships,
                fighters,
                repair_craft,
                turrets,
                tube_spinners,
                world_meshes,
                setup.video_options.show_player_target_lines(),
                setup.video_options.show_collision_chunks(),
                entity_overlay,
                setup.presentation,
                setup.health_maximums,
                setup.laser_reserve,
                setup.observer_deposit_zone_radius};
    }
    [[nodiscard]] auto is_valid(bool require_presentation = true) const noexcept -> bool;
    void get_validation_errors(TArray<FString>& errors,
                               bool require_presentation = true,
                               settings::Presentation const& presentation = {},
                               bool uses_repair_craft = false) const;

#if WITH_EDITOR
    EDataValidationResult IsDataValid(FDataValidationContext& context) const override;
#endif

    UPROPERTY(EditAnywhere, Category = "Level")
    FScenarioClassConfig classes;

    UPROPERTY(EditAnywhere, Category = "Level")
    FLaserProjectileConfig laser_projectiles;

    UPROPERTY(EditAnywhere, Category = "Level")
    FCapitalShipConfig capital_ships;

    UPROPERTY(EditAnywhere, Category = "Level")
    FFighterConfig fighters;

    UPROPERTY(EditAnywhere, Category = "Level")
    FRepairCraftConfig repair_craft;

    UPROPERTY(EditAnywhere, Category = "Level")
    FTurretConfig turrets;

    UPROPERTY(EditAnywhere, Category = "Level")
    FTubeSpinnerConfig tube_spinners;

    UPROPERTY(EditAnywhere, Category = "Level")
    FWorldEntityMeshes world_meshes;

    UPROPERTY(EditAnywhere, Category = "Level")
    FCollisionGridConfig collision_grid;

    UPROPERTY(EditAnywhere, Category = "Debug")
    FDrawDebugConfig laser_debug_drawer;

    UPROPERTY(EditAnywhere, Category = "UI", meta = (ShowOnlyInnerProperties))
    FEntityOverlaySettings entity_overlay;
};

} // namespace ioj
