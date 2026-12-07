#include <ioj/sim/levels/level_memory_manager.h>

#if defined(IOJ_WITH_TRACY)
#include <ioj/sim/profiling.h>

#include <sandbox/profiling/memory.h>
#endif

namespace ioj::sim {
LevelMemoryManager::LevelMemoryManager(std::pmr::memory_resource& memory,
                                       std::size_t const tick_memory_capacity_bytes,
                                       std::size_t const phase_memory_capacity_bytes,
                                       std::size_t const level_memory_capacity_bytes)
    : game_memory_{memory}
    , level_memory_{level_memory_capacity_bytes, game_memory_}
    , tick_memory_{tick_memory_capacity_bytes, game_memory_}
    , phase_memory_{phase_memory_capacity_bytes, game_memory_} {}

void LevelMemoryManager::finish_tick() {
    tick_memory_.reset();
    phase_memory_.reset();
#if defined(IOJ_WITH_TRACY)
    if (profiling::is_connected()) {
        auto const tick{tick_memory_.stats()};
        auto const phase{phase_memory_.stats()};
        auto const game{game_memory_.stats()};
        ioj::profiling::record_tick_memory(game.live_bytes,
                                           game.peak_live_bytes,
                                           tick.last_frame_payload_bytes +
                                               phase.last_frame_payload_bytes,
                                           tick.overflow_count + phase.overflow_count);
    }
#endif
}
}
