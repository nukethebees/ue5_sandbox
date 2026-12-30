#pragma once

#include <ioj/index_span.h>
#include <ioj/input/physical/event_kind.h>
#include <ioj/input/physical/physical_input_tables.h>
#include <ioj/virtual_array.h>

#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace ioj {
struct PhysicalInputBatch {
    struct Entry {
        PhysicalEventKind kind;
        std::size_t row;
    };

    void text_input(std::string_view value) {
        auto const first{text_bytes.size()};
        text_bytes.push_back(std::span{value});
        order.push_back({PhysicalEventKind::Text, text.size()});
        text.push_back(IndexSpan::from_half_open(first, text_bytes.size()));
    }
    void
        button(PhysicalKey key, host::Modifiers modifiers, ButtonState state, bool repeat = false) {
        buttons.reserve(buttons.size() + 1);
        auto const row{buttons.unchecked_add_uninitialised(1)};
        buttons.keys()[row] = key;
        buttons.modifiers()[row] = modifiers;
        buttons.states()[row] = state;
        buttons.repeats()[row] = repeat;
        order.push_back({PhysicalEventKind::Button, row});
    }
    void
        pointer_button(Vector2f position, PhysicalKey key, ButtonState state, std::uint8_t clicks) {
        pointer_buttons.reserve(pointer_buttons.size() + 1);
        auto const row{pointer_buttons.unchecked_add_uninitialised(1)};
        pointer_buttons.positions()[row] = position;
        pointer_buttons.keys()[row] = key;
        pointer_buttons.states()[row] = state;
        pointer_buttons.clicks()[row] = clicks;
        order.push_back({PhysicalEventKind::PointerButton, row});
    }
    void axis(PhysicalKey key, float position) {
        axes.reserve(axes.size() + 1);
        auto const row{axes.unchecked_add_uninitialised(1)};
        axes.keys()[row] = key;
        axes.positions()[row] = position;
        order.push_back({PhysicalEventKind::Axis, row});
    }
    void motion(Vector2f position, Vector2f delta) {
        motions.reserve(motions.size() + 1);
        auto const row{motions.unchecked_add_uninitialised(1)};
        motions.positions()[row] = position;
        motions.deltas()[row] = delta;
        order.push_back({PhysicalEventKind::PointerMotion, row});
    }
    void wheel(Vector2f position, float steps) {
        wheels.reserve(wheels.size() + 1);
        auto const row{wheels.unchecked_add_uninitialised(1)};
        wheels.positions()[row] = position;
        wheels.steps()[row] = steps;
        order.push_back({PhysicalEventKind::Wheel, row});
    }
    void clear() {
        order.clear();
        text.clear();
        text_bytes.clear();
        buttons.reset();
        pointer_buttons.reset();
        axes.reset();
        motions.reset();
        wheels.reset();
    }

    VirtualArray<Entry> order;
    VirtualArray<IndexSpan> text;
    VirtualArray<char> text_bytes;
    PhysicalButtonsRows buttons;
    PhysicalPointerButtonsRows pointer_buttons;
    PhysicalAxesRows axes;
    PhysicalMotionsRows motions;
    PhysicalWheelsRows wheels;
};
}
