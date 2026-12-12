#include <ioj/sim/missiles.h>

#include <ioj/sim/collision/spatial_query_manager.h>
#include <ioj/sim/collision/trace_hits.h>
#include <ioj/sim/explosion_queue.h>
#include <ioj/vector_value_math.h>
#include <ioj/vectors3f.h>

#include <algorithm>
#include <cstdint>

namespace ioj::sim {
void Missiles::prepare_tick(float dt) {
    cooldown_ -= dt;
    if (pending_player_.is_valid()) {
        auto const index{entities_.num()};
        entities_.add_defaulted(1);
        auto const rows{entities_.view()};
        rows.view_locations().resolve().set(index, origin_);
        rows.view_directions().resolve().set(index, direction_);
        rows.remaining_distances()[index] = config_.max_distance;
        rows.instigator_ids()[index] = pending_player_;
        pending_player_ = {};
    }
}

void Missiles::request_launch(Vector3f origin, Vector3f direction, EntityId player) {
    if (cooldown_ > 0.0) {
        return;
    }
    origin_ = origin;
    direction_ = direction;
    pending_player_ = player;
    cooldown_ = config_.fire_cooldown;
}

void Missiles::simulate(float dt,
                        SpatialQueryManager const& spatial,
                        ExplosionQueue& explosions,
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
    auto const players{rows.instigator_ids()};
    auto const step{config_.projectile_speed * dt};
    for (std::uint32_t i{}; i < count; ++i) {
        auto const distance{std::min(step, distances[i])};
        destinations.set(i, locations[i] + directions[i] * distance);
        distances[i] -= distance;
    }
    spatial.trace_closest_lines(
        locations.const_view(), destinations.const_view(), hits.view(), players);
    auto const results{hits.const_view()};
    auto const flags{results.hits()};
    auto const impacts{results.view_locations().resolve()};
    for (std::uint32_t i{}; i < count; ++i) {
        if (flags[i].value() != 0) {
            explosions.enqueue(
                {{impacts[i], ExplosionStyle::Missile}, config_.explosion, players[i]});
            distances[i] = 0.f;
        } else {
            locations.set(i, destinations[i]);
        }
        if (distances[i] <= 0.f) {
            removals_.push_back(i);
        }
    }
}

void Missiles::commit_removals() {
    while (!removals_.empty()) {
        entities_.remove_at_swap(removals_.back(), 1);
        removals_.pop_back();
    }
}
}
