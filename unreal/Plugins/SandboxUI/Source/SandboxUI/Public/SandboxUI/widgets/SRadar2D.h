#pragma once

#include <ioj/ui/types.h>

#include "Styling/SlateBrush.h"
#include "UObject/GCObject.h"
#include "Widgets/SLeafWidget.h"

#include <vector>

struct SANDBOXUI_API FRadar2DContactStyle {
    FRadar2DContactStyle();

    FSlateBrush brush;
    FLinearColor tint{FLinearColor::White};
    FVector2f rendered_size{6.0f, 6.0f};
};

struct SANDBOXUI_API FRadar2DStyleBucket {
    FRadar2DContactStyle style;
    std::vector<ioj::ui::Vector2f> positions;
};

struct SANDBOXUI_API FRadar2DPresentation {
    FRadar2DPresentation();

    FSlateBrush background_brush;
    FLinearColor background_tint{0.02f, 0.025f, 0.035f, 1.0f};
    FVector2f desired_size{256.0f, 256.0f};
};

class SANDBOXUI_API SRadar2D
    : public SLeafWidget
    , public FGCObject {
  public:
    SLATE_BEGIN_ARGS(SRadar2D)
        : _Range{1.0f} {}
    SLATE_ARGUMENT(float, Range)
    SLATE_ARGUMENT(FRadar2DPresentation, Presentation)
    SLATE_END_ARGS()

    void Construct(FArguments const& args);
    [[nodiscard]] bool set_buckets(TArray<FRadar2DStyleBucket> buckets);

    FVector2D ComputeDesiredSize(float layout_scale_multiplier) const override;
    int32 OnPaint(FPaintArgs const& args,
                  FGeometry const& allotted_geometry,
                  FSlateRect const& culling_rect,
                  FSlateWindowElementList& out_draw_elements,
                  int32 layer_id,
                  FWidgetStyle const& widget_style,
                  bool parent_enabled) const override;

    void AddReferencedObjects(FReferenceCollector& collector) override;
    FString GetReferencerName() const override;
  private:
    static bool is_valid_style(FRadar2DContactStyle const& style);
    static bool is_valid_presentation(FRadar2DPresentation const& presentation);

    FRadar2DPresentation presentation_;
    TArray<FRadar2DStyleBucket> buckets_;
    float range_{1.0f};
};
