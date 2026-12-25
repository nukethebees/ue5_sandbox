#pragma once

#include <ioj/frame_array.h>
#include <ioj/sim/collision/trace_hits.h>
#include <ioj/sim/entities/entity_id.h>
#include <ioj/vectors3f.h>

#include <cstdint>
#include <memory_resource>

namespace ioj::sim {
struct TracePositions {
    explicit TracePositions(std::pmr::memory_resource* const resource)
        : xs{resource}
        , ys{resource}
        , zs{resource} {}

    auto prepare(std::uint32_t const count) -> Vectors3f::View<false> {
        // Filtered traces and missed hits can leave rows unwritten. Discard them before growth.
        xs.clear();
        ys.clear();
        zs.clear();

        xs.set_num_uninitialised(count);
        ys.set_num_uninitialised(count);
        zs.set_num_uninitialised(count);
        return {count, xs.data(), ys.data(), zs.data()};
    }

    auto view(std::uint32_t const count) const -> Vectors3f::View<true> {
        return {count, xs.data(), ys.data(), zs.data()};
    }

    FrameArray<float> xs;
    FrameArray<float> ys;
    FrameArray<float> zs;
};

struct TraceHitScratch {
    explicit TraceHitScratch(std::pmr::memory_resource* const resource)
        : locations{resource}
        , entities{resource} {}

    auto prepare(std::uint32_t const count) -> TraceHits::View<false> {
        locations.prepare(count);
        entities.set_num(count);
        return {
            count, locations.xs.data(), locations.ys.data(), locations.zs.data(), entities.data()};
    }

    auto view() const -> TraceHits::View<true> {
        return {entities.num(),
                locations.xs.data(),
                locations.ys.data(),
                locations.zs.data(),
                entities.data()};
    }

    TracePositions locations;
    FrameArray<EntityId> entities;
};
} // namespace ioj::sim
