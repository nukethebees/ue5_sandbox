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
void LevelControls::capture_observer_pick_bounds() {
    auto const bounds{simulation.spatial_query_manager().entity_collision_bounds()};
    auto const ids{bounds.entity_ids()};
    auto const minimum{bounds.view_min_points().resolve()};
    auto const maximum{bounds.view_max_points().resolve()};
    auto const& lookups{simulation.entity_tables().lookups};

    // The host returns the camera ray after the next simulation advance.
    pick_bounds.clear();
    pick_bounds.reserve(ids.size());
    for (std::uint32_t row{}; row < ids.size(); ++row) {
        if (lookups.has_live_handle(ids[row])) {
            pick_bounds.push_back({ids[row], {minimum[row], maximum[row]}});
        }
    }
}
void LevelControls::pick_observer_entity(Vector3f origin,
                                         Vector3f direction,
                                         float tolerance_per_cm) {
    auto const& spatial{simulation.spatial_query_manager()};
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
    sim::EntityId near_miss{};
    auto nearest_expanded{sim::collision::no_trace_hit};
    for (auto const& candidate : pick_bounds) {
        auto const& box{candidate.box};
        auto const t{sim::collision::trace_aabb(origin, inverse, delta, box.min, box.max)};
        if (t < nearest) {
            nearest = t;
            selected_entity = candidate.id;
        }

        if (selected_entity.is_valid()) {
            continue;
        }

        auto const centre{(box.min + box.max) * 0.5f};
        auto const padding{dot(centre - origin, direction) * tolerance_per_cm};
        if (padding <= 0.f) {
            continue;
        }

        Vector3f const margin{padding, padding, padding};
        auto const expanded_hit{
            sim::collision::trace_aabb(origin, inverse, delta, box.min - margin, box.max + margin)};
        if (expanded_hit < nearest_expanded) {
            nearest_expanded = expanded_hit;
            near_miss = candidate.id;
        }
    }

    if (!selected_entity.is_valid()) {
        selected_entity = near_miss;
    }
}
}
