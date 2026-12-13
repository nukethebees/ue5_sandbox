#pragma once

#include <ioj/sim/entities/entity_type_run.h>
#include <ioj/sim/entities/spatial_columns.h>
#include <ioj/single_allocation/removal.h>

#include <algorithm>
#include <cassert>
#include <cstdint>
#include <functional>
#include <limits>
#include <memory_resource>
#include <span>
#include <vector>

namespace ioj::sim {
// Only the dense spatial partitions need indirection. The simulation owner
// supplies the matching ID column when the partition is compacted.
class DenseOrder {
  public:
    explicit DenseOrder(std::pmr::memory_resource& memory)
        : positions_{&memory} {}
    auto contains(EntityId id) const -> bool {
        return id.index() < positions_.size() && positions_[id.index()] != missing;
    }

    template <typename Column>
    auto get(EntityId id, Column column) const -> decltype(auto) {
        return column[position(id)];
    }
    void set(EntityId id, auto column, auto value) const { column.set(position(id), value); }

    template <typename T>
    auto bind(std::span<T> column) const {
        return [this, column](EntityId id) -> T& { return column[position(id)]; };
    }

    void gather(EntityTypeRun const& run,
                vectors3f::ConstView positions,
                vectors3f::ConstView velocities,
                vectors3f::View output,
                vectors3f::View speeds,
                std::span<std::uint8_t> found) const;
    void scatter(EntityTypeRun const& run,
                 vectors3f::ConstView positions,
                 vectors3f::ConstView velocities,
                 motion::CompactView destination) const;

    void add_defaulted(std::span<EntityId const> ids, auto& primary, auto&... aligned) {
        auto first{primary.num()};
        assert(((aligned.num() == first) && ...));
        auto const count{static_cast<std::uint32_t>(ids.size())};
        for (std::uint32_t i{}; i < count; ++i) {
            assert(ids[i].index() == positions_.size());
            positions_.push_back(first++);
        }

        primary.add_defaulted(count);
        (aligned.add_defaulted(count), ...);
    }

    void retire(auto& owner,
                std::span<EntityId const> victims,
                std::pmr::memory_resource& scratch,
                auto&... aligned) {
        if (victims.empty()) {
            return;
        }
        auto const ids{owner.const_view().entity_ids()};
        assert(((aligned.num() == ids.size()) && ...));
        std::pmr::vector<std::uint32_t> removed{&scratch};
        removed.reserve(victims.size());
        for (auto const id : victims) {
            auto const index{position(id)};
            assert(ids[index] == id);
            removed.push_back(index);
            positions_[id.index()] = missing;
        }
        std::ranges::sort(removed, std::greater{});
        soa_storage_detail::for_each_removal_run(static_cast<std::uint32_t>(ids.size()),
                                                 removed,
                                                 [&](auto destination, auto source, auto count) {
                                                     for (std::uint32_t i{}; i < count; ++i) {
                                                         positions_[ids[source + i].index()] =
                                                             destination + i;
                                                     }
                                                 });
        (aligned.remove_at_swap(removed), ...);
        owner.remove_at_swap(removed);
    }
  private:
    auto position(EntityId id) const -> std::uint32_t {
        assert(contains(id));
        return positions_[id.index()];
    }
    static constexpr auto missing{std::numeric_limits<std::uint32_t>::max()};
    std::pmr::vector<std::uint32_t> positions_;
};
} // namespace ioj::sim
