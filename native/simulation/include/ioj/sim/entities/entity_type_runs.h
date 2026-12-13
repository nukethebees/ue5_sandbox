#pragma once

#include <ioj/frame_array.h>
#include <ioj/frame_memory_resource.h>
#include <ioj/sim/entities/entity_id.h>
#include <ioj/sim/index_span.h>

#include <algorithm>
#include <array>
#include <cassert>
#include <cstdint>
#include <numeric>
#include <span>
#include <utility>

namespace ioj::sim {
struct EntityTypeRun {
    EntityType type;
    IndexSpan rows;
    auto operator==(EntityTypeRun const&) const -> bool = default;
};

struct EntityTypeRuns {
    static constexpr auto capacity{enum_count<EntityType>()};
    auto populated() const { return std::span{runs}.first(count); }
    std::array<EntityTypeRun, capacity> runs{};
    std::uint32_t count{};
};

struct SortedEntityBatch {
    explicit SortedEntityBatch(std::span<EntityId const> sorted,
                               std::span<std::uint32_t const> permutation = {})
        : ids{sorted}
        , order{permutation} {
        assert(order.empty() || order.size() == ids.size());
        assert(std::in_range<std::uint32_t>(ids.size()));
        assert(std::ranges::is_sorted(ids));
        auto const count{static_cast<std::uint32_t>(ids.size())};
        for (std::uint32_t first{}; first < count && ids[first] != EntityId{};) {
            auto const type{ids[first].entity_type()};
            assert(std::to_underlying(type) < EntityTypeRuns::capacity);
            auto end{first + 1};
            while (end < count && ids[end].entity_type() == type) {
                ++end;
            }
            groups.runs[groups.count++] = {type, {first, end - first}};
            first = end;
        }
    }

    auto output_row(std::uint32_t index) const -> std::uint32_t {
        return order.empty() ? index : order[index];
    }
    std::span<EntityId const> ids;
    std::span<std::uint32_t const> order;
    EntityTypeRuns groups;
};

inline auto group_entity_ids(std::span<EntityId const> ids,
                             std::span<EntityId> sorted,
                             std::span<std::uint32_t> order) -> SortedEntityBatch {
    assert(order.size() >= ids.size() && sorted.size() >= ids.size());
    order = order.first(ids.size());
    sorted = sorted.first(ids.size());
    std::iota(order.begin(), order.end(), 0u);
    std::ranges::sort(order, {}, [ids](auto row) { return ids[row]; });
    std::ranges::transform(order, sorted.begin(), [ids](auto row) { return ids[row]; });
    return SortedEntityBatch{sorted, order};
}

struct EntityQueryScratch {
    explicit EntityQueryScratch(FrameMemoryResource* memory)
        : sorted{memory}
        , order{memory} {}
    auto prepare(std::span<EntityId const> ids) -> SortedEntityBatch {
        assert(std::in_range<std::uint32_t>(ids.size()));
        auto const count{static_cast<std::uint32_t>(ids.size())};
        sorted.set_num(count);
        order.set_num(count);
        return group_entity_ids(ids, sorted, order);
    }
    FrameArray<EntityId> sorted;
    FrameArray<std::uint32_t> order;
};
}
