#pragma once

#include <ioj/levels/minefield.h>

#include <GameFramework/Actor.h>

#include "MineProxy.generated.h"

class UBoxComponent;
class USphereComponent;
class UInstancedStaticMeshComponent;

namespace ioj {
UENUM()
enum class EMinefieldShape : uint8 { Box, Sphere };

// Previews an individual mine placement for level export.
UCLASS(meta = (DisplayName = "Mine Proxy"))
class SPACEGAME_API AMineProxy : public AActor {
    GENERATED_BODY()
  public:
    AMineProxy();

    UPROPERTY(EditInstanceOnly, Category = "Level Authoring", meta = (DisplayName = "Export"))
    bool export_to_script{true};

    UPROPERTY(VisibleAnywhere, Category = "Level Authoring")
    TObjectPtr<UInstancedStaticMeshComponent> preview;

    void OnConstruction(FTransform const& transform) override;
};

// Previews the volume and generated mine positions for an authored field.
UCLASS(meta = (DisplayName = "Minefield Proxy"))
class SPACEGAME_API AMinefieldProxy : public AMineProxy {
    GENERATED_BODY()
  public:
    AMinefieldProxy();
    void OnConstruction(FTransform const& transform) override;
    auto definition() const -> levels::Minefield;

    UPROPERTY(EditInstanceOnly, Category = "Level Authoring")
    EMinefieldShape shape{EMinefieldShape::Box};

    UPROPERTY(EditInstanceOnly,
              Category = "Level Authoring",
              meta = (EditCondition = "shape == EMinefieldShape::Box",
                      EditConditionHides,
                      Units = "cm",
                      ClampMin = "0"))
    FVector half_extents{10000., 10000., 10000.};

    UPROPERTY(EditInstanceOnly,
              Category = "Level Authoring",
              meta = (EditCondition = "shape == EMinefieldShape::Sphere",
                      EditConditionHides,
                      Units = "cm",
                      ClampMin = "0"))
    float radius{10000.f};

    UPROPERTY(EditInstanceOnly,
              Category = "Level Authoring",
              meta = (ClampMin = "0", ClampMax = "50000"))
    int32 count{100};

    UPROPERTY(VisibleInstanceOnly, Category = "Level Authoring")
    FString placement_error;

  private:
    UPROPERTY()
    TObjectPtr<UBoxComponent> box_;

    UPROPERTY()
    TObjectPtr<USphereComponent> sphere_;
};
}
