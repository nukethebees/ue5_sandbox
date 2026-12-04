#pragma once
#include "SpaceGamePresentation/entities/ShipHealth.h"
#include "SpaceGamePresentation/presentation/HudCrosshairDistances.h"
#include "SpaceGamePresentation/presentation/widgets/SimulationHudWidget.h"

#include "SandboxUI/Radar/RadarFrameStore.h"
#include "SandboxUI/Radar/RadarTypes.h"

#include "Blueprint/UserWidget.h"
#include "CoreMinimal.h"

#include "ShipHudWidget.generated.h"

class UImage;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UNativeWidgetHost;
class UBorder;
class SRadarWidget;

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

    void set_font_size(int32 const new_font_size);
    auto get_font_size() const noexcept -> int32 { return font_size; }

    void set_radar_frame_store(FRadarFrameStoreConstPtr frame_store);
    void set_radar_style(FRadarStyle const& style);

  protected:
    int32 NativePaint(FPaintArgs const& args,
                      FGeometry const& geometry,
                      FSlateRect const& culling_rect,
                      FSlateWindowElementList& elements,
                      int32 layer,
                      FWidgetStyle const& style,
                      bool parent_enabled) const override;
    void NativePreConstruct() override;
    void NativeConstruct() override;
    void NativeTick(FGeometry const& geometry, float delta_time) override;
    auto RebuildWidget() -> TSharedRef<SWidget> override;
    void ReleaseSlateResources(bool release_children) override;

    void update_crosshair_colours();
    void apply_radar_colours();
    void set_widget_visibility_checked(UWidget* const widget,
                                       ESlateVisibility const new_visibility);

    UPROPERTY(meta = (BindWidget))
    UShipHealthWidget* health_widget{nullptr};

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "UI")
    int32 font_size{24};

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
    FRadarFrameStoreConstPtr radar_frame_store_;
    FRadarStyle radar_style_;
    TSharedPtr<SRadarWidget> radar_widget_;
    FLinearColor radar_colour_{};
    FLinearColor reticle_normal_colour_{FLinearColor::Green};
    FLinearColor reticle_warning_colour_{FLinearColor::Yellow};
    FLinearColor reticle_danger_colour_{FLinearColor::Red};

    UPROPERTY(meta = (BindWidget))
    UNativeWidgetHost* radar_host{nullptr};
    UPROPERTY(meta = (BindWidget))
    UBorder* radar_background{nullptr};
};

} // namespace ioj
