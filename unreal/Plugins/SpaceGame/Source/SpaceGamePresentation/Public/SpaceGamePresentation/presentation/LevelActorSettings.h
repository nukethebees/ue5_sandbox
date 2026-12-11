#pragma once
#include <ioj/presentation/entity_overlay_health_maximums.h>
#include <ioj/settings/settings.h>
#include <SpaceGamePresentation/presentation/LevelPresentationSettings.h>
#include <SpaceGamePresentation/presentation/WorldEntityMeshes.h>
#include <SpaceGamePresentation/support/DrawDebugConfig.h>

#include <CoreMinimal.h>

#include "LevelActorSettings.generated.h"

class UMaterialInterface;
class UStaticMesh;
namespace ioj {

USTRUCT(BlueprintType)
struct SPACEGAMEPRESENTATION_API FLaserProjectileConfig {
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, Category = "Visuals")
    TObjectPtr<UStaticMesh> mesh{nullptr};

    UPROPERTY(EditAnywhere, Category = "Visuals")
    TObjectPtr<UMaterialInterface> material{nullptr};
};

USTRUCT(BlueprintType)
struct SPACEGAMEPRESENTATION_API FCapitalShipConfig {
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, Category = "Visuals")
    TObjectPtr<UStaticMesh> mesh{nullptr};

    UPROPERTY(EditAnywhere, Category = "Visuals")
    TObjectPtr<UMaterialInterface> material{nullptr};
};

USTRUCT(BlueprintType)
struct SPACEGAMEPRESENTATION_API FFighterConfig {
    GENERATED_BODY()

    FFighterConfig() {
        debug_draw.colour = FColor{0, 129, 255};
        debug_draw.line_thickness = 20.f;
    }

    UPROPERTY(EditAnywhere, Category = "Debug")
    FDebugDrawStyle debug_draw;

    UPROPERTY(EditAnywhere, Category = "Visuals")
    TObjectPtr<UStaticMesh> mesh{nullptr};
};

USTRUCT(BlueprintType)
struct SPACEGAMEPRESENTATION_API FRepairCraftConfig {
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, Category = "Visuals")
    TObjectPtr<UStaticMesh> mesh{nullptr};
};

USTRUCT(BlueprintType)
struct SPACEGAMEPRESENTATION_API FTurretConfig {
    GENERATED_BODY()

    FTurretConfig() {
        debug_draw.colour = FColor{255, 135, 0};
        debug_draw.font_scale = 2.f;
    }

    UPROPERTY(EditAnywhere, Category = "Debug")
    FDebugDrawStyle debug_draw;
    inline static FName const fire_point_socket{TEXT("FirePoint")};

    UPROPERTY(EditAnywhere, Category = "Visuals")
    TObjectPtr<UStaticMesh> mesh{nullptr};
};

} // namespace ioj

struct SPACEGAMEPRESENTATION_API FLevelVisualConfig {
    ioj::FLaserProjectileConfig laser_projectiles;
    ioj::FCapitalShipConfig capital_ships;
    ioj::FFighterConfig fighters;
    ioj::FRepairCraftConfig repair_craft;
    ioj::FTurretConfig turrets;
    ioj::FWorldEntityMeshes world_meshes;
    bool show_player_target_lines{};
    bool show_collision_chunks{};
    ioj::FEntityOverlaySettings entity_overlay;
    ioj::settings::Presentation presentation;
    ioj::presentation::EntityOverlayHealthMaximums health_maximums;
    int32 laser_instance_reserve{};
    double observer_deposit_zone_radius{};
};
