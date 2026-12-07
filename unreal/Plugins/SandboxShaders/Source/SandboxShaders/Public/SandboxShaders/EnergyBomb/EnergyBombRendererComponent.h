#pragma once

#include "Components/PrimitiveComponent.h"
#include "CoreMinimal.h"

#include "EnergyBombRendererComponent.generated.h"

class UMaterialInterface;
namespace SandboxShaders::EnergyBomb {
struct FUpload;
}

USTRUCT(BlueprintType)
struct SANDBOXSHADERS_API FEnergyBombSettings {
    GENERATED_BODY()

    bool operator==(FEnergyBombSettings const&) const = default;

    UPROPERTY(EditAnywhere,
              BlueprintReadWrite,
              Category = "Energy Bomb",
              meta = (ClampMin = "0", Units = "cm"))
    float radius{12000.0f};

    UPROPERTY(EditAnywhere,
              BlueprintReadWrite,
              Category = "Energy Bomb",
              meta = (ClampMin = "0", Units = "s"))
    float duration{2.8f};

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Energy Bomb")
    FLinearColor colour{0.18f, 0.65f, 1.0f, 1.0f};

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Energy Bomb", meta = (ClampMin = "0"))
    float intensity{20.0f};

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Energy Bomb", meta = (ClampMin = "0"))
    float outer_wave_multiplier{1.0f};

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Energy Bomb", meta = (ClampMin = "0"))
    float glare_strength{0.0f};

    UPROPERTY(EditAnywhere,
              BlueprintReadWrite,
              Category = "Energy Bomb",
              meta = (ClampMin = "0.001"))
    float inner_size_multiplier{1.0f};

    UPROPERTY(EditAnywhere,
              BlueprintReadWrite,
              Category = "Energy Bomb",
              meta = (ClampMin = "0.001"))
    float inner_expansion_speed{1.0f};
};

UCLASS(ClassGroup = (Rendering), meta = (BlueprintSpawnableComponent))
class SANDBOXSHADERS_API UEnergyBombRendererComponent final : public UPrimitiveComponent {
    GENERATED_BODY()
  public:
    UEnergyBombRendererComponent();

    UFUNCTION(BlueprintCallable, Category = "Energy Bomb")
    void spawn_bomb(FVector const& world_location, FEnergyBombSettings const& settings);
    void spawn_bombs(TConstArrayView<FVector3f> centres, FEnergyBombSettings const& settings);
    void clear_bombs();
    float glare_for_view(FVector const& camera_location, FVector const& camera_forward) const;

    void TickComponent(float delta_time,
                       ELevelTick tick_type,
                       FActorComponentTickFunction* tick_function) override;
    FPrimitiveSceneProxy* CreateSceneProxy() override;
    void SendRenderDynamicData_Concurrent() override;
    FBoxSphereBounds CalcBounds(FTransform const& local_to_world) const override;
    void GetUsedMaterials(TArray<UMaterialInterface*>& out_materials,
                          bool get_debug_materials = false) const override;
  private:
    struct FBatch {
        FEnergyBombSettings settings;
        TArray<FVector4f> instances;
    };
    TSharedRef<SandboxShaders::EnergyBomb::FUpload> snapshot();

    UPROPERTY()
    TObjectPtr<UMaterialInterface> material_;

    TArray<FBatch> batches_;
    TArray<TSharedRef<SandboxShaders::EnergyBomb::FUpload>> staging_;
    FBox world_bounds_{ForceInit};
    bool added_{};
};
