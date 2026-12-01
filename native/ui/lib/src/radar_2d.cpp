#include "ioj/ui/radar_2d.h"

#include <algorithm>
#include <cmath>

namespace ioj::ui::radar_2d {
auto make_layout(Vector2f const widget_size, float const range) noexcept -> Layout {
    auto const width{std::max(widget_size.x(), 0.0f)};
    auto const height{std::max(widget_size.y(), 0.0f)};
    auto const side{std::min(width, height)};
    auto const origin{Vector2f{(width - side) * 0.5f, (height - side) * 0.5f}};
    auto const size{Vector2f{side, side}};
    auto const centre{Vector2f{origin.x() + size.x() * 0.5f, origin.y() + size.y() * 0.5f}};
    auto const pixels_per_unit{std::isfinite(range) && range > 0.0f ? side / (range * 2.0f) : 0.0f};
    return {.origin = origin, .size = size, .centre = centre, .pixels_per_unit = pixels_per_unit};
}

auto to_local(Vector2f const radar_position, Layout const& layout) noexcept -> Vector2f {
    return {layout.centre.x() + radar_position.x() * layout.pixels_per_unit,
            layout.centre.y() - radar_position.y() * layout.pixels_per_unit};
}

auto is_valid_extent(Vector2f const extent) noexcept -> bool {
    return is_positive_finite(extent);
}

}
