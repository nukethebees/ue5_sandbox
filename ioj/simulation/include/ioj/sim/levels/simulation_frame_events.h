#pragma once
#include <ioj/sim/entities/entity_death_info.h>
#include <ioj/sim/entities/entity_frame_changes.h>
#include <ioj/sim/entities/entity_identity_layout.h>
#include <ioj/sim/lasers/laser_hit_details.h>
#include <ioj/sim/levels/explosion_event.h>
#include <ioj/sim/levels/frame_event_counts.h>
#include <ioj/sim/player/player_events.h>
#include <ioj/sim/sim_tick.h>

#include <cstdint>
#include <limits>
#include <memory_resource>
#include <vector>

namespace ioj::sim {
// Accumulate fixed-tick occurrences until the next outer advance.
struct SimulationFrameEvents {
    using TickCounts = FrameEventCounts;

    static_assert(entity_lifetime_capacities[EntityType::CapitalShip] <=
                  std::numeric_limits<std::uint32_t>::max() / 2);
    static_assert(entity_lifetime_capacities[EntityType::Turret] <=
                  std::numeric_limits<std::uint32_t>::max() / 2);

    explicit SimulationFrameEvents(std::pmr::memory_resource& memory)
        : ticks{&memory}
        , explosions{&memory}
        , deaths{entity_identity_capacity, 0}
        , laser_impacts{std::numeric_limits<std::uint32_t>::max(), 0}
        , capital_changes{2 * entity_lifetime_capacities[EntityType::CapitalShip], 0}
        , turret_changes{2 * entity_lifetime_capacities[EntityType::Turret], 0}
        , player{&memory} {}

    void clear(SimTick tick) {
        base_tick = tick;
        ticks.clear();
        explosions.clear();
        deaths.reset();
        laser_impacts.reset();
        capital_changes.reset();
        turret_changes.reset();
        player.clear();
    }

    SimTick base_tick{};
    std::pmr::vector<TickCounts> ticks;
    std::pmr::vector<ExplosionEvent> explosions;
    EntityDeathInfo deaths;
    LaserHitDetails laser_impacts;
    EntityFrameChanges capital_changes;
    EntityFrameChanges turret_changes;
    player::PlayerEvents player;
};
}
