#pragma once

#include <ioj/input/physical/event_kind.h>
#include <ioj/input/physical/physical_input_tables.h>
#include <ioj/virtual_array.h>

#include <cstddef>

namespace ioj {
struct PhysicalInputBatch {
    struct Entry {
        PhysicalEventKind kind;
        std::size_t row;
    };

    void button(PhysicalKey key, host::Modifiers modifiers, ButtonState state) {
        buttons.reserve(buttons.size() + 1);
        auto const row{buttons.unchecked_add_uninitialised(1)};
        buttons.keys()[row] = key;
        buttons.modifiers()[row] = modifiers;
        buttons.states()[row] = state;
        order.push_back({PhysicalEventKind::Button, row});
    }
    void axis(PhysicalKey key, float position) {
        axes.reserve(axes.size() + 1);
        auto const row{axes.unchecked_add_uninitialised(1)};
        axes.keys()[row] = key;
        axes.positions()[row] = position;
        order.push_back({PhysicalEventKind::Axis, row});
    }
    void motion(Vector2f delta) {
        motions.reserve(motions.size() + 1);
        auto const row{motions.unchecked_add_uninitialised(1)};
        motions.deltas()[row] = delta;
        order.push_back({PhysicalEventKind::PointerMotion, row});
    }
    void wheel(float steps) {
        wheels.reserve(wheels.size() + 1);
        auto const row{wheels.unchecked_add_uninitialised(1)};
        wheels.steps()[row] = steps;
        order.push_back({PhysicalEventKind::Wheel, row});
    }
    void clear() {
        order.clear();
        buttons.reset();
        axes.reset();
        motions.reset();
        wheels.reset();
    }

    VirtualArray<Entry> order;
    PhysicalButtonsRows buttons;
    PhysicalAxesRows axes;
    PhysicalMotionsRows motions;
    PhysicalWheelsRows wheels;
};
}
