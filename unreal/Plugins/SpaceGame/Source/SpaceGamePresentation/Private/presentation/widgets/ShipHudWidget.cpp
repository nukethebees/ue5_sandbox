#include "SpaceGamePresentation/presentation/widgets/ShipHudWidget.h"

#include <SandboxGameShared/utilities/macros/null_checks.hpp>
#include <SpaceGamePresentation/presentation/widgets/ShipHealthWidget.h>
#include <SpaceGamePresentation/ui/style/GameUiStyle.h>

#include <Brushes/SlateRoundedBoxBrush.h>
#include <Components/CanvasPanelSlot.h>
#include <Components/Image.h>
#include <Materials/MaterialInstanceDynamic.h>
#include <Materials/MaterialInterface.h>
#include <Rendering/DrawElements.h>

namespace ioj {
void UShipHudWidget::set_mouse_steering(TOptional<FVector2D> const displacement) {
    if (mouse_steering_ == displacement) {
        return;
    }

    mouse_steering_ = displacement;
    if (auto const widget{GetCachedWidget()}) {
        widget->Invalidate(EInvalidateWidgetReason::Paint);
    }
}

int32 UShipHudWidget::NativePaint(FPaintArgs const& args,
                                  FGeometry const& geometry,
                                  FSlateRect const& culling_rect,
                                  FSlateWindowElementList& elements,
                                  int32 layer,
                                  FWidgetStyle const& style,
                                  bool parent_enabled) const {
    layer =
        Super::NativePaint(args, geometry, culling_rect, elements, layer, style, parent_enabled);
    if (!mouse_steering_) {
        return layer;
    }
    FVector2f const centre{FVector2f{geometry.GetLocalSize()} * 0.5f};
    float const radius{0.25f * FMath::Min(centre.X, centre.Y)};
    static FSlateRoundedBoxBrush const ring{
        FLinearColor::Transparent, FLinearColor{1.f, 1.f, 1.f, 0.6f}, 1.5f};
    static FSlateRoundedBoxBrush const pointer{FLinearColor::White};
    auto const draw_disc{[&](FVector2f position, float r, FSlateBrush const& brush) {
        FSlateDrawElement::MakeBox(
            elements,
            ++layer,
            geometry.ToPaintGeometry(FVector2f{2.f * r},
                                     FSlateLayoutTransform{position - FVector2f{r}}),
            &brush,
            ESlateDrawEffect::None,
            brush.GetTint(style));
    }};
    draw_disc(centre, radius, ring);
    draw_disc(centre + FVector2f{*mouse_steering_} * radius, 3.f, pointer);
    return layer;
}

void UShipHudWidget::NativeConstruct() {
    Super::NativeConstruct();
    SetVisibility(ESlateVisibility::HitTestInvisible);

    RETURN_IF_NULLPTR(crosshair_material);
    RETURN_IF_NULLPTR(far_crosshair_widget);
    RETURN_IF_NULLPTR(near_crosshair_widget);

    near_crosshair_material_instance = UMaterialInstanceDynamic::Create(crosshair_material, this);
    far_crosshair_material_instance = UMaterialInstanceDynamic::Create(crosshair_material, this);

    RETURN_IF_NULLPTR(near_crosshair_material_instance);
    RETURN_IF_NULLPTR(far_crosshair_material_instance);

    near_crosshair_widget->SetBrushFromMaterial(near_crosshair_material_instance);
    far_crosshair_widget->SetBrushFromMaterial(far_crosshair_material_instance);
    update_crosshair_colours();
}

void UShipHudWidget::apply_ui_style(FGameUiStyle const& style) {
    Super::apply_ui_style(style);
    reticle_normal_colour_ = style.hud().reticle_normal;
    if (health_widget) {
        health_widget->apply_hud_style(style.hud());
    }
    if (near_crosshair_material_instance && far_crosshair_material_instance) {
        update_crosshair_colours();
    }
}

void UShipHudWidget::set_health(FShipHealth value) {
    RETURN_IF_NULLPTR(health_widget);
    health_widget->set_health(value);
}
void UShipHudWidget::set_crosshair_positions(FVector2d near, FVector2d far) {
    RETURN_IF_NULLPTR(far_crosshair_widget);
    RETURN_IF_NULLPTR(near_crosshair_widget);

    TRY_INIT_PTR(far_slot, Cast<UCanvasPanelSlot>(far_crosshair_widget->Slot));
    TRY_INIT_PTR(near_slot, Cast<UCanvasPanelSlot>(near_crosshair_widget->Slot));

    far_slot->SetPosition(far);
    near_slot->SetPosition(near);
}

void UShipHudWidget::update_crosshair_colours() {
    RETURN_IF_NULLPTR(near_crosshair_material_instance);
    RETURN_IF_NULLPTR(far_crosshair_material_instance);

    FName const name{TEXT("colour")};
    near_crosshair_material_instance->SetVectorParameterValue(name, reticle_normal_colour_);
    far_crosshair_material_instance->SetVectorParameterValue(name, reticle_normal_colour_);
}

void UShipHudWidget::set_crosshair_widget_visibility(ESlateVisibility const new_visibility) {
    RETURN_IF_NULLPTR(far_crosshair_widget);
    RETURN_IF_NULLPTR(near_crosshair_widget);
    far_crosshair_widget->SetVisibility(new_visibility);
    near_crosshair_widget->SetVisibility(new_visibility);
}

} // namespace ioj
