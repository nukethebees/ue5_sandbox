#pragma once

#include <ioj/gfx/starfield_settings.h>

#include "Components/PrimitiveComponent.h"
#include "CoreMinimal.h"

#include "GpuStarfieldComponent.generated.h"

class UMaterialInterface;

namespace ioj {
USTRUCT(BlueprintType)
struct SANDBOXSHADERS_API FGpuStarfieldColours {
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GPU Starfield")
    FLinearColor galactic_haze{0.18f, 0.22f, 0.35f, 1.0f};

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GPU Starfield")
    FLinearColor galactic_core{0.8f, 0.42f, 0.18f, 1.0f};

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GPU Starfield")
    FLinearColor nebular_knot{0.42f, 0.16f, 0.55f, 1.0f};
};

} // namespace ioj

namespace ioj {
UCLASS(ClassGroup = (Rendering))
class SANDBOXSHADERS_API UGpuStarfieldComponent final : public UPrimitiveComponent {
    GENERATED_BODY()
  public:
    UGpuStarfieldComponent();

    auto settings() const noexcept -> starfield::Settings const& { return settings_; }

    // Settings must come from the validated native starfield resolver.
    void apply_settings(starfield::Settings const& settings, FGpuStarfieldColours const& colours);

    FPrimitiveSceneProxy* CreateSceneProxy() override;
    FBoxSphereBounds CalcBounds(FTransform const& local_to_world) const override;
    void SendRenderDynamicData_Concurrent() override;
    void GetUsedMaterials(TArray<UMaterialInterface*>& out_materials,
                          bool get_debug_materials = false) const override;

#if WITH_EDITOR
    // Marquee selection tests the sky bounds independently of bSelectable.
    bool ComponentIsTouchingSelectionBox(FBox const&, bool, bool) const override { return false; }
    bool ComponentIsTouchingSelectionFrustum(FConvexVolume const&, bool, bool) const override {
        return false;
    }
#endif

  private:
    UPROPERTY()
    TObjectPtr<UMaterialInterface> material_;

    starfield::Settings settings_;
    FGpuStarfieldColours colours_;
    bool has_settings_{false};
};

} // namespace ioj
