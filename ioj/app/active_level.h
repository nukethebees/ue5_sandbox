#pragma once

#include "app/launch_request.h"
#include <ioj/levels/control_context.h>
#include <ioj/levels/launch_options.h>
#include <ioj/presentation/observer_camera.h>
#include <ioj/rigid_transform3f.h>
#include <ioj/sim/entities/entity_type.h>
#include <ioj/sim/levels/level_result.h>
#include <ioj/sim/levels/level_sim.h>
#include <ioj/sim/levels/level_sim_init_data.h>
#include <ioj/sim/levels/level_state.h>

#include <chrono>
#include <memory_resource>
#include <optional>
#include <utility>

namespace ioj {
struct ActiveLevel {
    ActiveLevel(std::pmr::memory_resource& memory,
                LaunchRequest const& launch,
                sim::LevelSimInitData&& data,
                std::optional<sim::LevelResult>& tick_zero_end_result)
        : options{launch.options}
        , simulation{std::move(data), memory, tick_zero_end_result} {}

    void resume() {
        if (simulation.requested_state() == sim::LevelState::Paused) {
            simulation.resume();
            previous_frame = std::chrono::steady_clock::now();
        }
    }

    void follow_player() {
        constexpr auto type{sim::EntityType::PlayerShip};
        auto const& tables{simulation.entity_tables()};
        if (options.control_context != levels::ControlContext::Player || tables.ids(type).empty()) {
            return;
        }

        RigidTransform3f const root{tables.orientations(type)[0], tables.locations(type)[0]};
        camera.transform = RigidTransform3f{.location = {-1000.f, 0.f, 250.f}} * root;
    }

    levels::LaunchOptions options;
    sim::LevelSim simulation;
    presentation::ObserverCamera camera;
    std::chrono::steady_clock::time_point previous_frame{std::chrono::steady_clock::now()};
};
}
