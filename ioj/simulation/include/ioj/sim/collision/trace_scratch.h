#pragma once

#include <ioj/frame_array.h>
#include <ioj/memory/memory_resource.h>
#include <ioj/sim/entities/entity_id.h>
#include <ioj/vector_views.h>

#include <cstdint>

namespace ioj::sim {
struct TracePositions {
    explicit TracePositions(memory::MemoryResource* const resource) noexcept
        : xs{resource}
        , ys{resource}
        , zs{resource} {}

    auto prepare(std::uint32_t const count) noexcept -> Vec3fView<false> {
        // Filtered traces and missed hits can leave rows unwritten. Discard them before growth.
        xs.clear();
        ys.clear();
        zs.clear();

        xs.set_num_uninitialised(count);
        ys.set_num_uninitialised(count);
        zs.set_num_uninitialised(count);
        return {count, xs.data(), ys.data(), zs.data()};
    }

    auto view(std::uint32_t const count) const noexcept -> Vec3fView<true> {
        return {count, xs.data(), ys.data(), zs.data()};
    }

    FrameArray<float> xs;
    FrameArray<float> ys;
    FrameArray<float> zs;
};

struct TraceHitScratch {
    explicit TraceHitScratch(memory::MemoryResource* const resource) noexcept
        : locations{resource}
        , entities{resource} {}

    auto prepare(std::uint32_t const count) noexcept -> Vec3fView<false> {
        auto const hit_locations{locations.prepare(count)};
        entities.set_num(count);
        return hit_locations;
    }

    TracePositions locations;
    FrameArray<EntityId> entities;
};
} // namespace ioj::sim
