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
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace ioj::sim::beams {
Sim::Sim(std::pmr::memory_resource& memory)
    : energy_{memory}
    , results_{&memory}
    , remainders_{
          make_enum_array<EntityType>([&memory] { return std::pmr::vector<double>{&memory}; })} {}

void Sim::reset_emitter(EntityId source) {
    auto& remainders{remainders_[source.entity_type()]};
    if (source.index() < remainders.size()) {
        remainders[source.index()] = 0.0;
    }
}

void Sim::simulate(SpatialQueryManager const& spatial,
                   double const tick_rate,
                   DamageQueue& damage,
                   FrameMemoryResource& scratch) {
    SANDBOX_PROFILE_SCOPE("beams::Sim::simulate");
    results_.clear();

    auto const beams{energy_.rows()};
    auto const styles{beams.styles()};
    auto const emitters{beams.sources()};
    auto const origins{beams.view_starts().resolve()};
    auto const aims{beams.view_ends().resolve()};
    auto const beam_count{beams.num()};
    FrameArray<std::uint32_t> weapon_rows{&scratch};
    Vectors3f starts{scratch};
    Vectors3f ends{scratch};
    FrameArray<EntityId> sources{&scratch};
    for (std::uint32_t row{}; row < beam_count; ++row) {
        if (styles[row] == BeamStyle::Attack) {
            weapon_rows.add(row);
            starts.add(vector_at(origins, row));
            ends.add(vector_at(aims, row));
            sources.add(emitters[row]);
        }
    }

    auto const count{sources.num()};
    if (count == 0) {
        return;
    }

    TraceHits hits{scratch};
    hits.set_num(count);
    spatial.trace_closest_lines(
        starts.const_view().resolve(), ends.const_view().resolve(), hits.view(), sources.view());
    auto const hit_ids{hits.const_view().entities()};
    auto const positions{hits.const_view().view_locations().resolve()};
    auto const ids{beams.ids()};
    auto const targets{beams.targets()};
    auto const damage_rates{beams.damage_per_second()};
    for (std::uint32_t trace{}; trace < count; ++trace) {
        auto const row{weapon_rows[trace]};
        auto const hit{hit_ids[trace]};
        auto const source{emitters[row]};
        auto const mine{hit.is_valid() && hit.entity_type() == EntityType::Mine};
        auto const asteroid{hit.is_valid() && hit.entity_type() == EntityType::Asteroid};
        auto const missile{hit.is_valid() && hit.entity_type() == EntityType::Missile};
        if (hit != targets[row] && !mine && !asteroid && !missile) {
            results_.push_back({source, {}});
            energy_.set_contact(ids[row], {}, false);
            continue;
        }

        results_.push_back({source, hit});
        auto const end{hit == targets[row] ? vector_at(aims, row) : vector_at(positions, trace)};
        energy_.set_contact(ids[row], end, true);
        if (mine) {
            damage.add(hit, 0, source);
            continue;
        }

        // Accumulate the DPS numerator so 30 hits at 1 DPS and 30 Hz pay exactly 1 HP.
        auto& remainders{remainders_[source.entity_type()]};
        auto const index{source.index()};
        if (index >= remainders.size()) {
            remainders.resize(static_cast<std::size_t>(index) + 1);
        }
        auto& pending{remainders[index]};
        pending += damage_rates[row];
        if (pending >= tick_rate) {
            auto const whole{std::floor(pending / tick_rate)};
            pending = std::fmod(pending, tick_rate);
            constexpr auto max_damage{
                static_cast<double>(std::numeric_limits<std::int32_t>::max())};
            damage.add(hit, static_cast<std::int32_t>(std::min(whole, max_damage)), source);
        }
    }
}
}
