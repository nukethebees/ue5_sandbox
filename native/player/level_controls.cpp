#include "player/level_controls.h"

#include <ioj/sim/collision/collision_grid.h>
#include <ioj/sim/levels/level_sim.h>
#include <ioj/vector_value_math.h>

#include <cstddef>
#include <cstdint>

namespace ioj {
auto LevelControls::input_context() const -> InputContext {
    switch (context) {
        case levels::ControlContext::Observer:
            return InputContext::Observer;
        case levels::ControlContext::Benchmark:
            return InputContext::Benchmark;
        case levels::ControlContext::Player: {
            auto const* ship{simulation.player_ship_simulation()};
            if (ship && ship->is_alive(simulation.entity_tables().health)) {
                return InputContext::Gameplay;
            }
            break;
        }
        case levels::ControlContext::None:
            break;
    }
    return InputContext::Menu;
}
void LevelControls::set_simulation_mode(levels::LaunchMode mode) {
    auto const state{simulation.requested_state()};
    if (mode == levels::LaunchMode::Paused && state == sim::LevelState::Running) {
        simulation.pause();
    } else if (mode == levels::LaunchMode::Running && state == sim::LevelState::Paused) {
        simulation.resume();
        previous_frame = std::chrono::steady_clock::now();
    }
}
void LevelControls::pick_observer_entity(Vector3f origin, Vector3f direction) {
    auto const& spatial{simulation.spatial_query_manager()};
    auto const bounds{spatial.entity_collision_bounds()};
    auto const ids{bounds.entity_ids()};
    auto const minimum{bounds.view_min_points().resolve()};
    auto const maximum{bounds.view_max_points().resolve()};
    auto const& lookups{simulation.entity_tables().lookups};

    auto const reach{size(origin) + size(sim::collision::grid_half_size(spatial.grid_spec()))};
    auto const delta{direction * reach};
    Vector3f inverse{};
    for (std::size_t axis{}; axis < 3; ++axis) {
        if (delta[axis] != 0.f) {
            inverse[axis] = 1.f / delta[axis];
        }
    }

    selected_entity = {};
    auto nearest{sim::collision::no_trace_hit};
    for (std::uint32_t row{}; row < ids.size(); ++row) {
        auto const t{
            sim::collision::trace_aabb(origin, inverse, delta, minimum[row], maximum[row])};
        auto const id{ids[row]};
        if (t < nearest && lookups.for_type(id.entity_type()).entries()[id.index()].is_valid()) {
            nearest = t;
            selected_entity = id;
        }
    }
}
}
