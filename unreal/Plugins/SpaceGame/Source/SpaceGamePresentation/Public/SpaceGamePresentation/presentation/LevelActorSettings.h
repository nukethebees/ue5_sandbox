#pragma once
#include <ioj/presentation/entity_overlay_health_maximums.h>
#include <ioj/settings/settings.h>
#include <SpaceGamePresentation/presentation/LevelPresentationSettings.h>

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

    UPROPERTY(EditAnywhere, Category = "Visuals")
    TObjectPtr<UStaticMesh> mesh{nullptr};
};

USTRUCT(BlueprintType)
struct SPACEGAMEPRESENTATION_API FTurretConfig {
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, Category = "Visuals")
    TObjectPtr<UStaticMesh> mesh{nullptr};
};

} // namespace ioj

struct SPACEGAMEPRESENTATION_API FLevelVisualConfig {
    ioj::FLaserProjectileConfig laser_projectiles;
    ioj::FCapitalShipConfig capital_ships;
    ioj::FFighterConfig fighters;
    ioj::FTurretConfig turrets;
    ioj::FEntityOverlaySettings entity_overlay;
    ioj::settings::Presentation presentation;
    ioj::presentation::EntityOverlayHealthMaximums health_maximums;
    int32 laser_instance_reserve{};
};
