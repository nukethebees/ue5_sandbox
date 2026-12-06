#pragma once

#include <ioj/input/input_actions.h>
#include <ioj/input/logical/actions.h>
#include <ioj/levels/control_context.h>
#include <ioj/levels/launch_mode.h>
#include <ioj/sim/entities/entity_id.h>
#include <ioj/vector.h>

#include <chrono>

namespace ioj {
namespace sim {
struct LevelSim;
}

struct LevelControls {
    auto input_context() const -> InputContext;
    void set_simulation_mode(levels::LaunchMode mode);
    void pick_observer_entity(Vector3f origin, Vector3f direction);

    sim::LevelSim& simulation;
    levels::ControlContext context;
    levels::LaunchMode launch_mode;
    std::chrono::steady_clock::time_point previous_frame{};
    host::BenchmarkAction benchmark_action{};
    sim::EntityId selected_entity{};
};
}
