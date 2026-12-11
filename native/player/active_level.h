#pragma once

#include "player/application_queue.h"
#include <ioj/world_aabb.h>
#include <ioj/levels/control_context.h>
#include <ioj/levels/launch_options.h>
#include <ioj/levels/presentation_mode.h>
#include <ioj/memory/bump_resource.h>
#include <ioj/sim/levels/level_result.h>
#include <ioj/sim/levels/level_sim.h>
#include <ioj/sim/levels/level_sim_init_data.h>
#include <ioj/sim/levels/level_state.h>

#include <chrono>
#include <memory_resource>
#include <optional>
#include <utility>
#include <vector>

namespace ioj::host {
struct ObserverPickRay;
}

namespace ioj {
struct ActiveLevel {
#if !defined(IOJ_SHIPPING) || !IOJ_SHIPPING
    struct InspectableEntity {
        sim::EntityId id;
        WorldAABB bounds;
    };
#endif

    ActiveLevel(std::pmr::memory_resource& upstream,
                LaunchRequest&& launch,
                sim::LevelSimInitData&& data,
                std::optional<sim::LevelResult>& tick_zero_end_result)
        : arena{data.level_metadata.initial_game_arena_bytes(
                    memory::BumpResource::default_capacity_bytes), upstream}
        , source{std::move(launch.level)}
        , options{std::move(launch.options)}
        , simulation{std::move(data), arena, &tick_zero_end_result}
#if !defined(IOJ_SHIPPING) || !IOJ_SHIPPING
        , inspectable_entities{&arena}
#endif
    {}

    auto control_context() const -> levels::ControlContext {
        return options.presentation_mode == levels::PresentationMode::SimulationOnly
                 ? levels::ControlContext::Benchmark
                 : options.control_context;
    }

    void resume() {
        if (simulation.requested_state() == sim::LevelState::Paused) {
            simulation.resume();
            previous_frame = std::chrono::steady_clock::now();
        }
    }

#if !defined(IOJ_SHIPPING) || !IOJ_SHIPPING
    void capture_observer_pick_bounds();
    void pick_observer_entity(host::ObserverPickRay const& ray);
#endif

    memory::BumpResource arena;
    AvailableLevel source;
    levels::LaunchOptions options;
    sim::LevelSim simulation;
    std::chrono::steady_clock::time_point previous_frame{};
#if !defined(IOJ_SHIPPING) || !IOJ_SHIPPING
    std::pmr::vector<InspectableEntity> inspectable_entities;
    Vector3d observer_position{};
    sim::EntityId selected_entity{};
#endif
};
}
