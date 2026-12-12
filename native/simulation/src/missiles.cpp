#include <ioj/sim/missiles.h>

#include <ioj/sim/collision/spatial_query_manager.h>
#include <ioj/sim/collision/trace_hits.h>
#include <ioj/sim/explosions.h>
#include <ioj/vector_value_math.h>
#include <ioj/vectors3f.h>

#include <algorithm>
#include <cstdint>

namespace ioj::sim {
void Missiles::commit_launches() {
    for (auto const& request : launches_) {
        auto const index{entities_.num()};
        entities_.add_defaulted(1);
        auto const rows{entities_.view()};
        rows.view_locations().resolve().set(index, request.origin);
        rows.view_directions().resolve().set(index, request.direction);
        rows.remaining_distances()[index] = max_distance_;
        rows.instigator_ids()[index] = request.instigator;
    }
    launches_.clear();
}

void Missiles::simulate(SpatialQueryManager const& spatial,
                        EntityLookupTables const& lookups,
                        Explosions& explosions,
                        std::pmr::vector<MissileIndex>& removals,
                        std::pmr::memory_resource& scratch) {
    auto const count{entities_.num()};
    if (count == 0) {
        return;
    }

    Vectors3f ends{scratch};
    TraceHits hits{scratch};
    ends.set_num(count);
    hits.set_num(count);
    auto const destinations{ends.view().resolve()};
    auto const rows{entities_.view()};
    auto const locations{rows.view_locations().resolve()};
    auto const directions{rows.view_directions().resolve()};
    auto const distances{rows.remaining_distances()};
    auto const instigators{rows.instigator_ids()};

    for (std::uint32_t i{}; i < count; ++i) {
        auto const distance{std::min(distance_per_tick_, distances[i])};
        destinations.set(i, locations[i] + directions[i] * distance);
        distances[i] -= distance;
    }
    spatial.trace_closest_lines(
        &lookups, locations.const_view(), destinations.const_view(), hits.view(), instigators);
    auto const results{hits.const_view()};
    auto const flags{results.hits()};
    auto const impacts{results.view_locations().resolve()};
    for (std::uint32_t i{}; i < count; ++i) {
        if (flags[i].value() != 0) {
            explosions.enqueue({impacts[i], missile_explosion, instigators[i]});
            distances[i] = 0.f;
        } else {
            locations.set(i, destinations[i]);
        }
        if (distances[i] <= 0.f) {
            removals.push_back(i);
        }
    }
}

void Missiles::commit_removals(std::pmr::vector<MissileIndex>& removals) {
    while (!removals.empty()) {
        entities_.remove_at_swap(removals.back(), 1);
        removals.pop_back();
    }
}
}
