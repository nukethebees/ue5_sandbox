#pragma once

#include <ioj/frame_memory_resource.h>
#include <ioj/memory/statistics.h>
#include <ioj/sim/collision/chunk_directory.h>
#include <ioj/sim/entities/entity_id.h>
#include <ioj/sim/infrastructure/economy.h>

#include <chrono>
#include <cstddef>

namespace ioj::sim {
struct LevelSim;
}

namespace ioj {
struct DiagnosticsStats {
    using Clock = std::chrono::steady_clock;

    void draw(sim::LevelSim const& level, Clock::time_point now, sim::EntityId selected_entity);
    void suspend(sim::LevelSim const& level);

    Clock::time_point sampled_at{};
    double interval_seconds{};
    sim::collision::CollisionGridStatistics previous{};
    sim::collision::CollisionGridStatistics interval{};
    sim::Economy::ResourceTotals resource_totals{};
    sim::Economy::ResourceTotals in_transit{};
    memory::Statistics game{};
    std::size_t level_used{};
    std::size_t level_capacity{};
    FrameMemoryStats tick{};
    FrameMemoryStats phase{};
};
}
