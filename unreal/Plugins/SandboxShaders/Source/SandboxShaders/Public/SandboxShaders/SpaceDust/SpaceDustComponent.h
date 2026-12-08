#pragma once

#include <ioj/settings/space_dust.h>

#include "Components/PrimitiveComponent.h"
#include "CoreMinimal.h"

#include "SpaceDustComponent.generated.h"

class UMaterialInterface;

namespace ioj {
UCLASS(ClassGroup = (Rendering), meta = (BlueprintSpawnableComponent))
class SANDBOXSHADERS_API USpaceDustComponent final : public UPrimitiveComponent {
    GENERATED_BODY()
  public:
    USpaceDustComponent();

    void apply_settings(space_dust::Tuning const& settings);
    [[nodiscard]] auto get_settings() const -> space_dust::Tuning { return settings_; }
    void update_motion(FVector world_velocity);

    FPrimitiveSceneProxy* CreateSceneProxy() override;
    FBoxSphereBounds CalcBounds(FTransform const& local_to_world) const override;
    void SendRenderDynamicData_Concurrent() override;
    void GetUsedMaterials(TArray<UMaterialInterface*>& out_materials,
                          bool get_debug_materials = false) const override;
  private:
    void update_translation_phase();

    UPROPERTY()
    TObjectPtr<UMaterialInterface> material_;

    space_dust::Tuning settings_;
    FVector3f world_velocity_{FVector3f::ZeroVector};
    FVector3f translation_phase_{FVector3f::ZeroVector};
};

} // namespace ioj
