#include "SandboxUI/widgets/SScatterPlot.h"

#include "ChartPainter.h"
#include "WidgetMath.h"

#include "Internationalization/Text.h"
#include "Rendering/DrawElementTypes.h"
#include "Styling/CoreStyle.h"

namespace {
auto native_layout_settings(FScatterPlotStyle const& style)
    -> std::optional<ioj::ui::chart_layout::Settings> {
    return SandboxUI::Widgets::chart_layout_settings(style.chart_padding,
                                                     style.axis_thickness,
                                                     style.x_label_area_height,
                                                     style.y_label_area_width);
}
}

FScatterPlotStyle::FScatterPlotStyle()
    : label_font{FCoreStyle::GetDefaultFontStyle("Regular", 8)} {}

static auto is_valid_scatter_plot_domain(FScatterPlotDomain const& domain) -> bool {
    return FMath::IsFinite(domain.minimum_x) && FMath::IsFinite(domain.maximum_x) &&
           FMath::IsFinite(domain.minimum_y) && FMath::IsFinite(domain.maximum_y) &&
           domain.maximum_x > domain.minimum_x && domain.maximum_y > domain.minimum_y;
}

void SScatterPlot::Construct(FArguments const& args) {
    domain_ = args._Domain;
    if (!is_valid_scatter_plot_domain(domain_)) {
        domain_ = FScatterPlotDomain{};
    }

    style_ = args._Style;
    if (!is_valid_style(style_)) {
        style_ = FScatterPlotStyle{};
    }
    layout_settings_ = *native_layout_settings(style_);
}

void SScatterPlot::set_points(TArray<FScatterPlotPoint> points) {
    points_ = MoveTemp(points);
    Invalidate(EInvalidateWidgetReason::Paint);
}

FVector2D SScatterPlot::ComputeDesiredSize(float) const {
    return FVector2D{style_.desired_size};
}

int32 SScatterPlot::OnPaint(FPaintArgs const&,
                            FGeometry const& allotted_geometry,
                            FSlateRect const&,
                            FSlateWindowElementList& out_draw_elements,
                            int32 const layer_id,
                            FWidgetStyle const& widget_style,
                            bool const parent_enabled) const {
    auto const widget_size{FVector2f{allotted_geometry.GetLocalSize()}};
    auto const layout{ioj::ui::chart_layout::make_layout(
        {FMath::Max(widget_size.X, 0.0f), FMath::Max(widget_size.Y, 0.0f)}, layout_settings_)};
    auto const x_label_height{layout.label_area_height};
    auto const y_label_width{layout.y_label_area_width};
    auto const plot_size{FVector2f{layout.plot_size.x(), layout.plot_size.y()}};
    auto const plot_origin{FVector2f{layout.plot_origin.x(), layout.plot_origin.y()}};

    auto const enabled{ShouldBeEnabled(parent_enabled)};
    auto const draw_effect{enabled ? ESlateDrawEffect::None : ESlateDrawEffect::DisabledEffect};
    SandboxUI::Widgets::FChartPainter const painter{
        out_draw_elements, allotted_geometry, draw_effect};
    auto const inherited_tint{widget_style.GetColorAndOpacityTint()};
    auto const point_layer{layer_id};
    if (plot_size.X > 0.0f && plot_size.Y > 0.0f) {
        auto const clip_geometry{
            allotted_geometry.ToPaintGeometry(plot_size, FSlateLayoutTransform{plot_origin})};
        out_draw_elements.PushClip(FSlateClippingZone{clip_geometry});
        auto const half_size{style_.point_size * 0.5f};
        for (auto const& point : points_) {
            if (!SandboxUI::Widgets::is_finite_vector(point.position) ||
                point.position.X < domain_.minimum_x || point.position.X > domain_.maximum_x ||
                point.position.Y < domain_.minimum_y || point.position.Y > domain_.maximum_y) {
                continue;
            }

            auto const x{(point.position.X - domain_.minimum_x) /
                         (domain_.maximum_x - domain_.minimum_x)};
            auto const y{(point.position.Y - domain_.minimum_y) /
                         (domain_.maximum_y - domain_.minimum_y)};
            auto const centre{FVector2f{x * plot_size.X, (1.f - y) * plot_size.Y}};
            painter.box(point_layer,
                        plot_origin + centre - half_size,
                        style_.point_size,
                        point.color * inherited_tint);
        }
        out_draw_elements.PopClip();
    }

    auto const axis_layer{point_layer + 1};
    auto const axis_tint{style_.axis_color * inherited_tint};
    auto const axis_origin{FVector2f{plot_origin.X - style_.axis_thickness, plot_origin.Y}};
    painter.box(axis_layer,
                axis_origin,
                {style_.axis_thickness, plot_size.Y + style_.axis_thickness},
                axis_tint);
    painter.box(axis_layer,
                {axis_origin.X, axis_origin.Y + plot_size.Y},
                {plot_size.X + style_.axis_thickness, style_.axis_thickness},
                axis_tint);

    if (!is_valid_scatter_plot_domain(domain_)) {
        return axis_layer;
    }

    auto const label_tint{style_.label_color * inherited_tint};
    auto const x_label_y{plot_origin.Y + plot_size.Y + style_.axis_thickness};
    auto const half_plot_width{plot_size.X * 0.5f};
    painter.label(axis_layer,
                  {plot_origin.X, x_label_y},
                  {half_plot_width, x_label_height},
                  FText::AsNumber(domain_.minimum_x),
                  style_.label_font,
                  label_tint);
    painter.label(axis_layer,
                  {plot_origin.X + half_plot_width, x_label_y},
                  {half_plot_width, x_label_height},
                  FText::AsNumber(domain_.maximum_x),
                  style_.label_font,
                  label_tint);

    auto const half_plot_height{plot_size.Y * 0.5f};
    auto const y_label_x{style_.chart_padding.Left};
    painter.label(axis_layer,
                  {y_label_x, plot_origin.Y},
                  {y_label_width, half_plot_height},
                  FText::AsNumber(domain_.maximum_y),
                  style_.label_font,
                  label_tint);
    painter.label(axis_layer,
                  {y_label_x, plot_origin.Y + half_plot_height},
                  {y_label_width, half_plot_height},
                  FText::AsNumber(domain_.minimum_y),
                  style_.label_font,
                  label_tint);
    return axis_layer;
}

bool SScatterPlot::is_valid_style(FScatterPlotStyle const& style) {
    return SandboxUI::Widgets::is_nonnegative_vector(style.desired_size) &&
           native_layout_settings(style).has_value() &&
           SandboxUI::Widgets::is_finite_vector(style.point_size) && style.point_size.X > 0.0f &&
           style.point_size.Y > 0.0f;
}
