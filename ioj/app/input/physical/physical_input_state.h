#pragma once

#include <ioj/enum_traits.h>
#include <ioj/input/physical/button_state.h>
#include <ioj/input/physical/modifiers.h>
#include <ioj/input/physical/physical_key.h>

#include <array>
#include <cstddef>
#include <optional>
#include <span>

namespace ioj {
struct PhysicalInputState {
    auto held() const -> std::span<PhysicalKey const> {
        return std::span{held_}.first(held_count_);
    }
    void release_gamepad();
    auto track_button(PhysicalKey key, ButtonState edge, bool repeat = false) -> bool;
    auto axis_edge(PhysicalKey key, float magnitude) -> std::optional<ButtonState>;

    std::array<float, 6> gamepad_axes{};
    host::Modifiers modifiers{};
    WindowFocus focus{WindowFocus::Gained};

  private:
    std::array<PhysicalKey, EnumTraits<PhysicalKey>::values.size()> held_{};
    std::size_t held_count_{};
};

}
