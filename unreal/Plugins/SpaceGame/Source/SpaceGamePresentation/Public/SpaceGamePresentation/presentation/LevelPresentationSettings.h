#pragma once

#include <CoreMinimal.h>

#include "LevelPresentationSettings.generated.h"

class UMaterialInterface;
class UStaticMesh;

namespace ioj {
USTRUCT(BlueprintType)
struct FSoftTargetSettings {
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, Category = "Rendering")
    TObjectPtr<UStaticMesh> mesh{nullptr};

    UPROPERTY(EditAnywhere, Category = "Rendering")
    TObjectPtr<UMaterialInterface> material{nullptr};
};

USTRUCT(BlueprintType)
struct FEntityOverlaySettings {
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, Category = "Entity Overlay")
    FSoftTargetSettings soft_target;
};
}
