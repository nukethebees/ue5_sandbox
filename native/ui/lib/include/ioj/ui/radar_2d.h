#pragma once

#include "ioj/ui/types.h"

namespace ioj::ui::radar_2d {
struct Layout {
    Vector2f origin{};
    Vector2f size{};
    Vector2f centre{};
    float pixels_per_unit{};
};

[[nodiscard]] auto make_layout(Vector2f widget_size, float range) noexcept -> Layout;
[[nodiscard]] auto to_local(Vector2f radar_position, Layout const& layout) noexcept -> Vector2f;
[[nodiscard]] auto is_valid_extent(Vector2f extent) noexcept -> bool;

}
