#include "SandboxUI/widgets/SRadar2D.h"

#include <ioj/ui/radar_2d.h>

#include "Brushes/SlateColorBrush.h"
#include "Rendering/DrawElementTypes.h"

#include <utility>
#include <vector>

FRadar2DContactStyle::FRadar2DContactStyle()
    : brush{FSlateColorBrush{FLinearColor::White}} {}

FRadar2DPresentation::FRadar2DPresentation()
    : background_brush{FSlateColorBrush{FLinearColor::White}} {}

void SRadar2D::Construct(FArguments const& args) {
    presentation_ = args._Presentation;
    if (!is_valid_presentation(presentation_)) {
        presentation_ = FRadar2DPresentation{};
    }
    static_cast<void>(data_.set_range(args._Range));
}

bool SRadar2D::set_buckets(TArray<FRadar2DStyleBucket> buckets) {
    std::vector<ioj::ui::radar_2d::PositionList> positions;
    positions.reserve(static_cast<std::size_t>(buckets.Num()));
    for (auto& bucket : buckets) {
        if (!is_valid_style(bucket.style)) {
            return false;
        }
        positions.push_back(std::move(bucket.positions));
    }

    TArray<FRadar2DContactStyle> styles;
    styles.Reserve(buckets.Num());
    for (auto& bucket : buckets) {
        styles.Add(MoveTemp(bucket.style));
    }

    data_.set_buckets(positions);
    styles_ = MoveTemp(styles);
    check(static_cast<int32>(data_.bucket_count()) == styles_.Num());
    Invalidate(EInvalidateWidgetReason::Paint);
    return true;
}

FVector2D SRadar2D::ComputeDesiredSize(float) const {
    return FVector2D{presentation_.desired_size};
}

int32 SRadar2D::OnPaint(FPaintArgs const&,
                        FGeometry const& allotted_geometry,
                        FSlateRect const&,
                        FSlateWindowElementList& out_draw_elements,
                        int32 const layer_id,
                        FWidgetStyle const& widget_style,
                        bool const parent_enabled) const {
    auto const widget_size{FVector2f{allotted_geometry.GetLocalSize()}};
    auto const layout{
        ioj::ui::radar_2d::make_layout({widget_size.X, widget_size.Y}, data_.range())};
    if (layout.size.x() <= 0.0f) {
        return layer_id;
    }
    auto const layout_origin{FVector2f{layout.origin.x(), layout.origin.y()}};
    auto const layout_size{FVector2f{layout.size.x(), layout.size.y()}};

    auto const enabled{ShouldBeEnabled(parent_enabled)};
    auto const draw_effect{enabled ? ESlateDrawEffect::None : ESlateDrawEffect::DisabledEffect};
    auto const inherited_tint{widget_style.GetColorAndOpacityTint()};
    auto const radar_geometry{
        allotted_geometry.ToPaintGeometry(layout_size, FSlateLayoutTransform{layout_origin})};
    FSlateDrawElement::MakeBox(out_draw_elements,
                               layer_id,
                               radar_geometry,
                               &presentation_.background_brush,
                               draw_effect,
                               presentation_.background_tint * inherited_tint);

    auto const contact_layer{layer_id + 1};
    auto const radar_max{layout_origin + layout_size};
    out_draw_elements.PushClip(FSlateClippingZone{radar_geometry});
    auto const bucket_count{static_cast<int32>(data_.bucket_count())};
    for (int32 bucket_index{}; bucket_index < bucket_count; ++bucket_index) {
        auto const positions{data_.positions(bucket_index)};
        auto const contact_count{positions.xs.size()};
        if (contact_count == 0) {
            continue;
        }

        auto const& style{styles_[bucket_index]};
        auto const half_size{style.rendered_size * 0.5f};
        auto const tint{style.tint * inherited_tint};
        auto const xs{positions.xs};
        auto const ys{positions.ys};
        for (std::uint32_t contact_index{}; contact_index < contact_count; ++contact_index) {
            auto const native_centre{
                ioj::ui::radar_2d::to_local({xs[contact_index], ys[contact_index]}, layout)};
            auto const local_centre{FVector2f{native_centre.x(), native_centre.y()}};
            auto const top_left{local_centre - half_size};
            auto const bottom_right{local_centre + half_size};
            if (bottom_right.X <= layout_origin.X || bottom_right.Y <= layout_origin.Y ||
                top_left.X >= radar_max.X || top_left.Y >= radar_max.Y) {
                continue;
            }

            auto const contact_geometry{allotted_geometry.ToPaintGeometry(
                style.rendered_size, FSlateLayoutTransform{top_left})};
            FSlateDrawElement::MakeBox(out_draw_elements,
                                       contact_layer,
                                       contact_geometry,
                                       &style.brush,
                                       draw_effect,
                                       tint);
        }
    }
    out_draw_elements.PopClip();
    return contact_layer;
}

void SRadar2D::AddReferencedObjects(FReferenceCollector& collector) {
    presentation_.background_brush.AddReferencedObjects(collector);
    for (auto& style : styles_) {
        style.brush.AddReferencedObjects(collector);
    }
}

FString SRadar2D::GetReferencerName() const {
    return TEXT("SRadar2D");
}

bool SRadar2D::is_valid_style(FRadar2DContactStyle const& style) {
    return ioj::ui::radar_2d::is_valid_extent({style.rendered_size.X, style.rendered_size.Y});
}

bool SRadar2D::is_valid_presentation(FRadar2DPresentation const& presentation) {
    return FMath::IsFinite(presentation.desired_size.X) &&
           FMath::IsFinite(presentation.desired_size.Y) && presentation.desired_size.X >= 0.0f &&
           presentation.desired_size.Y >= 0.0f;
}
