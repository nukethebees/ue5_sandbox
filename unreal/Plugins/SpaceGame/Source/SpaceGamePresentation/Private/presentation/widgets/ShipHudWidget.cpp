#include "SpaceGamePresentation/presentation/widgets/ShipHudWidget.h"

#include "SandboxGameShared/utilities/macros/null_checks.hpp"
#include "SpaceGamePresentation/presentation/widgets/ShipHealthWidget.h"
#include "SpaceGamePresentation/ui/style/GameUiStyle.h"
#include "SpaceGameSimulation/support/logging/SandboxLogCategories.h"
#include <SpaceGamePresentation/support/logging/PresentationLogCategories.h>

#include "SandboxUI/Radar/SRadarWidget.h"

#include <Blueprint/WidgetTree.h>
#include <Brushes/SlateRoundedBoxBrush.h>
#include <Components/Border.h>
#include <Components/CanvasPanelSlot.h>
#include <Components/Image.h>
#include <Components/NativeWidgetHost.h>
#include <Components/TextBlock.h>
#include <Components/Widget.h>
#include <Materials/MaterialInstanceDynamic.h>
#include <Materials/MaterialInterface.h>
#include <Rendering/DrawElements.h>

namespace ioj {
auto UShipHudWidget::RebuildWidget() -> TSharedRef<SWidget> {
    auto const hud_content{Super::RebuildWidget()};
    if (IsValid(radar_background)) {
        radar_background->SetBrushColor(FLinearColor::Transparent);
    } else {
        UE_LOG(LogSandboxUI, Error, TEXT("Ship HUD has no radar background."));
    }
    auto const radar{SAssignNew(radar_widget_, SRadarWidget)};
    radar_widget_->set_frame_store(radar_frame_store_);
    radar_widget_->set_style(radar_style_);
    radar_widget_->SetVisibility(radar_frame_store_.IsValid() ? EVisibility::HitTestInvisible
                                                              : EVisibility::Collapsed);
    if (IsValid(radar_host)) {
        radar_host->SetContent(radar);
    } else {
        UE_LOG(LogSandboxUI, Error, TEXT("Ship HUD has no radar NativeWidgetHost."));
    }
    return hud_content;
}

void UShipHudWidget::ReleaseSlateResources(bool const release_children) {
    Super::ReleaseSlateResources(release_children);
    radar_widget_.Reset();
}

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

void UShipHudWidget::NativeTick(FGeometry const& geometry, float const delta_time) {
    Super::NativeTick(geometry, delta_time);

    if (radar_widget_.IsValid() && radar_frame_store_.IsValid()) {
        radar_widget_->render();
    }
}

void UShipHudWidget::set_radar_frame_store(FRadarFrameStoreConstPtr frame_store) {
    radar_frame_store_ = MoveTemp(frame_store);
    if (radar_widget_.IsValid()) {
        radar_widget_->set_frame_store(radar_frame_store_);
        radar_widget_->SetVisibility(radar_frame_store_.IsValid() ? EVisibility::HitTestInvisible
                                                                  : EVisibility::Collapsed);
    }
}

void UShipHudWidget::set_radar_style(FRadarStyle const& style) {
    radar_style_ = style;
    apply_radar_colours();
    if (radar_widget_.IsValid()) {
        radar_widget_->set_style(radar_style_);
    }
}

void UShipHudWidget::NativeConstruct() {
    Super::NativeConstruct();
    SetVisibility(ESlateVisibility::HitTestInvisible);
    set_font_size(font_size);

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

void UShipHudWidget::NativePreConstruct() {
    Super::NativePreConstruct();

    set_font_size(font_size);
}

void UShipHudWidget::apply_ui_style(FGameUiStyle const& style) {
    Super::apply_ui_style(style);
    auto const& hud_style{style.hud()};
    radar_colour_ = hud_style.radar;
    reticle_normal_colour_ = hud_style.reticle_normal;
    reticle_warning_colour_ = hud_style.reticle_warning;
    reticle_danger_colour_ = hud_style.reticle_danger;

    if (health_widget) {
        health_widget->apply_hud_style(hud_style);
    }

    if (WidgetTree) {
        WidgetTree->ForEachWidget([&hud_style](UWidget* const widget) {
            if (auto* const heading{Cast<UTextBlock>(widget)}) {
                apply_text_style(*heading, hud_style.heading_text);
            }
        });
    }

    apply_radar_colours();
    update_crosshair_colours();
}

void UShipHudWidget::set_font_size(int32 const new_font_size) {
    font_size = new_font_size;
    RETURN_IF_NULLPTR(health_widget);
    health_widget->set_font_size(font_size);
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

    UE_LOG(LogSandboxUI, Verbose, TEXT("Setting colour parameters."));

    near_crosshair_material_instance->SetVectorParameterValue(name, reticle_normal_colour_);
    far_crosshair_material_instance->SetVectorParameterValue(name, reticle_normal_colour_);
}

void UShipHudWidget::apply_radar_colours() {
    if (!has_ui_style()) {
        return;
    }

    radar_style_.player_color = radar_colour_;
    radar_style_.structure_color = radar_colour_;
    radar_style_.plane_color = FLinearColor::Transparent;
    if (radar_widget_.IsValid()) {
        radar_widget_->set_style(radar_style_);
    }
}
void UShipHudWidget::set_crosshair_widget_visibility(ESlateVisibility const new_visibility) {
    set_widget_visibility_checked(far_crosshair_widget, new_visibility);
    set_widget_visibility_checked(near_crosshair_widget, new_visibility);
}

void UShipHudWidget::set_widget_visibility_checked(UWidget* const widget,
                                                   ESlateVisibility const new_visibility) {
    check(IsValid(widget));
    widget->SetVisibility(new_visibility);
}

} // namespace ioj
