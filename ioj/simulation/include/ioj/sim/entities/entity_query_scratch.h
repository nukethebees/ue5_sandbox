#pragma once

#include <ioj/frame_array.h>
#include <ioj/memory/memory_resource.h>
#include <ioj/sim/entities/entity_runs.h>

#include <algorithm>
#include <cassert>
#include <cstdint>
#include <span>
#include <utility>

namespace ioj::sim {
struct EntityQueryScratch {
    explicit EntityQueryScratch(memory::MemoryResource* memory) noexcept
        : sorted{memory}
        , order{memory} {}
    auto prepare(std::span<EntityId const> ids) noexcept -> EntityRuns {
        assert(std::in_range<std::uint32_t>(ids.size()));
        if (std::ranges::is_sorted(ids)) {
            return EntityRuns{ids};
        }
        auto const count{static_cast<std::uint32_t>(ids.size())};
        sorted.set_num(count);
        order.set_num(count);
        return group_entity_ids(ids, sorted, order);
    }
    FrameArray<EntityId> sorted;
    FrameArray<std::uint32_t> order;
};
} // namespace ioj::sim
