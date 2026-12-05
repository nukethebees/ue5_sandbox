#include "ioj/sim/beams/sim.h"

#include <ioj/column_math.h>
#include <ioj/frame_array.h>
#include <ioj/frame_memory_resource.h>
#include <ioj/sim/collision/spatial_query_manager.h>
#include <ioj/sim/collision/trace_hits.h>
#include <ioj/sim/damage_queue.h>
#include <ioj/sim/profiling.h>
#include <ioj/vectors3f.h>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace ioj::sim::beams {
Sim::Sim(std::pmr::memory_resource& memory)
    : segments_{&memory}
    , results_{&memory}
    , remainders_{
          make_enum_array<EntityType>([&memory] { return std::pmr::vector<double>{&memory}; })} {}

void Sim::simulate(Commands const& commands,
                   SpatialQueryManager const& spatial,
                   double const tick_rate,
                   DamageQueue& damage,
                   FrameMemoryResource& scratch) {
    SANDBOX_PROFILE_SCOPE("beams::Sim::simulate");
    segments_.clear();
    results_.clear();
    for (auto const source : commands.reset_emitters) {
        assert(source.is_valid());
        auto& remainders{remainders_[source.entity_type()]};
        if (source.index() < remainders.size()) {
            remainders[source.index()] = 0.0;
        }
    }

    auto const requests{commands.fire_requests.view()};
    if (requests.empty()) {
        return;
    }

    Vectors3f starts{scratch};
    Vectors3f ends{scratch};
    FrameArray<EntityId> sources{&scratch};
    for (auto const& request : requests) {
        assert(request.source.is_valid() && request.target.is_valid());
        starts.add(request.muzzle);
        ends.add(request.aim);
        sources.add(request.source);
    }

    auto const count{sources.num()};
    TraceHits hits{scratch};
    hits.set_num(count);
    spatial.trace_closest_lines(
        starts.const_view().resolve(), ends.const_view().resolve(), hits.view(), sources.view());
    auto const hit_ids{hits.const_view().entities()};
    auto const positions{hits.const_view().view_locations().resolve()};
    for (std::uint32_t row{}; row < count; ++row) {
        auto const& request{requests[row]};
        auto const hit{hit_ids[row]};
        auto const mine{hit.is_valid() && hit.entity_type() == EntityType::Mine};
        auto const asteroid{hit.is_valid() && hit.entity_type() == EntityType::Asteroid};
        auto const missile{hit.is_valid() && hit.entity_type() == EntityType::Missile};
        if (hit != request.target && !mine && !asteroid && !missile) {
            results_.push_back({request.source, {}, {}});
            continue;
        }

        auto const impact{vector_at(positions, row)};
        results_.push_back({request.source, hit, impact});
        auto const end{hit == request.target ? request.aim : impact};
        segments_.push_back({request.muzzle, end, request.team, request.radius});
        if (mine) {
            damage.add(hit, 0, request.source);
            continue;
        }

        // Accumulate the DPS numerator so 30 hits at 1 DPS and 30 Hz pay exactly 1 HP.
        auto& remainders{remainders_[request.source.entity_type()]};
        auto const index{request.source.index()};
        if (index >= remainders.size()) {
            remainders.resize(static_cast<std::size_t>(index) + 1);
        }
        auto& pending{remainders[index]};
        pending += request.damage_per_second;
        if (pending >= tick_rate) {
            auto const whole{std::floor(pending / tick_rate)};
            pending = std::fmod(pending, tick_rate);
            constexpr auto max_damage{
                static_cast<double>(std::numeric_limits<std::int32_t>::max())};
            damage.add(hit, static_cast<std::int32_t>(std::min(whole, max_damage)), request.source);
        }
    }
}
}
