#pragma once
#include "SpaceGamePresentation/entities/ShipHealth.h"
#include "SpaceGamePresentation/presentation/HudCrosshairDistances.h"
#include "SpaceGamePresentation/presentation/widgets/SimulationHudWidget.h"

#include "Blueprint/UserWidget.h"
#include "CoreMinimal.h"

#include "ShipHudWidget.generated.h"

class UImage;
class UMaterialInterface;
class UMaterialInstanceDynamic;
namespace ioj {
class UShipHealthWidget;
class FGameUiStyle;

UCLASS()
class SPACEGAMEPRESENTATION_API UShipHudWidget : public USimulationHudWidget {
  public:
    GENERATED_BODY()

    void apply_ui_style(FGameUiStyle const& style) override;
    void set_health(FShipHealth value);
    void set_mouse_steering(TOptional<FVector2D> displacement);
    void set_crosshair_positions(FVector2d near, FVector2d far);
    void set_crosshair_widget_visibility(ESlateVisibility const new_visibility);
    void set_crosshair_distances(FHudCrosshairDistances const& value) {
        crosshair_distances = value;
    }
    auto get_crosshair_distances() const noexcept -> FHudCrosshairDistances const& {
        return crosshair_distances;
    }
  protected:
    int32 NativePaint(FPaintArgs const& args,
                      FGeometry const& geometry,
                      FSlateRect const& culling_rect,
                      FSlateWindowElementList& elements,
                      int32 layer,
                      FWidgetStyle const& style,
                      bool parent_enabled) const override;
    void NativeConstruct() override;

    void update_crosshair_colours();

    UPROPERTY(meta = (BindWidget))
    UShipHealthWidget* health_widget{nullptr};
    UPROPERTY(meta = (BindWidget))
    UImage* far_crosshair_widget{nullptr};
    UPROPERTY(meta = (BindWidget))
    UImage* near_crosshair_widget{nullptr};
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "UI")
    UMaterialInterface* crosshair_material{nullptr};
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "UI")
    UMaterialInstanceDynamic* near_crosshair_material_instance{nullptr};
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "UI")
    UMaterialInstanceDynamic* far_crosshair_material_instance{nullptr};

    TOptional<FVector2D> mouse_steering_;
    FHudCrosshairDistances crosshair_distances{};
    FLinearColor reticle_normal_colour_{FLinearColor::Green};
};

} // namespace ioj
