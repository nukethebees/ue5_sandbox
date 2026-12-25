#pragma once

#include <ioj/input/physical/event_kind.h>
#include <ioj/input/physical/physical_input_tables.h>

#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory_resource>
#include <string>
#include <vector>

namespace ioj {
struct PhysicalInputBatch {
    struct Entry {
        PhysicalEventKind kind;
        std::size_t row;
    };

    explicit PhysicalInputBatch(
        std::pmr::memory_resource& memory = *std::pmr::get_default_resource())
        : order{&memory}
        , text{&memory}
        , buttons{std::numeric_limits<std::uint32_t>::max(), 0}
        , pointer_buttons{std::numeric_limits<std::uint32_t>::max(), 0}
        , axes{std::numeric_limits<std::uint32_t>::max(), 0}
        , motions{std::numeric_limits<std::uint32_t>::max(), 0}
        , wheels{std::numeric_limits<std::uint32_t>::max(), 0} {}

    void
        button(PhysicalKey key, host::Modifiers modifiers, ButtonState state, bool repeat = false) {
        auto const index{buttons.size()};
        buttons.reserve(index + 1);
        auto const row{buttons.unchecked_add_uninitialised()};
        row.keys()[0] = key;
        row.modifiers()[0] = modifiers;
        row.states()[0] = state;
        row.repeats()[0] = repeat;
        order.push_back({PhysicalEventKind::Button, index});
    }
    void
        pointer_button(Vector2f position, PhysicalKey key, ButtonState state, std::uint8_t clicks) {
        auto const index{pointer_buttons.size()};
        pointer_buttons.reserve(index + 1);
        auto const row{pointer_buttons.unchecked_add_uninitialised()};
        row.positions()[0] = position;
        row.keys()[0] = key;
        row.states()[0] = state;
        row.clicks()[0] = clicks;
        order.push_back({PhysicalEventKind::PointerButton, index});
    }
    void axis(PhysicalKey key, float position) {
        auto const index{axes.size()};
        axes.reserve(index + 1);
        auto const row{axes.unchecked_add_uninitialised()};
        row.keys()[0] = key;
        row.positions()[0] = position;
        order.push_back({PhysicalEventKind::Axis, index});
    }
    void motion(Vector2f position, Vector2f delta) {
        auto const index{motions.size()};
        motions.reserve(index + 1);
        auto const row{motions.unchecked_add_uninitialised()};
        row.positions()[0] = position;
        row.deltas()[0] = delta;
        order.push_back({PhysicalEventKind::PointerMotion, index});
    }
    void wheel(Vector2f position, float steps) {
        auto const index{wheels.size()};
        wheels.reserve(index + 1);
        auto const row{wheels.unchecked_add_uninitialised()};
        row.positions()[0] = position;
        row.steps()[0] = steps;
        order.push_back({PhysicalEventKind::Wheel, index});
    }
    void clear() {
        order.clear();
        text.clear();
        buttons.reset();
        pointer_buttons.reset();
        axes.reset();
        motions.reset();
        wheels.reset();
    }

    std::pmr::vector<Entry> order;
    std::pmr::vector<std::string> text;
    PhysicalButtonsRows buttons;
    PhysicalPointerButtonsRows pointer_buttons;
    PhysicalAxesRows axes;
    PhysicalMotionsRows motions;
    PhysicalWheelsRows wheels;
};
}
