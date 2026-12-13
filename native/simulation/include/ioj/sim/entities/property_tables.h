#pragma once
#include <ioj/enum_array.h>
#include <ioj/levels/team.h>
#include <ioj/sim/entities/entity_id.h>
#include <ioj/sim/entities/entity_type_runs.h>
#include <ioj/sim/entities/health.h>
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
template <typename Value>
class DirectHullTable {
  public:
    explicit DirectHullTable(std::pmr::memory_resource& memory)
        : values_{
              make_enum_array<EntityType>([&memory] { return std::pmr::vector<Value>{&memory}; })} {
    }

    void append(EntityType type, std::span<EntityId const> ids, std::span<Value const> initial) {
        assert(is_hull(type) && type != EntityType::PlayerShip);
        assert(initial.size() == ids.size());
        auto& values{values_[type]};
        assert(ids.empty() || ids.front().index() == values.size());
        values.insert(values.end(), initial.begin(), initial.end());
    }
    void append(EntityType type, std::span<EntityId const> ids, Value initial) {
        assert(is_hull(type) && type != EntityType::PlayerShip);
        auto& values{values_[type]};
        assert(ids.empty() || ids.front().index() == values.size());
        values.insert(values.end(), ids.size(), initial);
    }
    auto columns(EntityType type) const -> std::span<Value const> { return values_[type]; }
    auto get(this auto& self, EntityId id) -> decltype(auto) {
        auto& values{self.values_[id.entity_type()]};
        assert(id.index() < values.size());
        return (values[id.index()]);
    }
    void gather(std::span<EntityId const> ids, std::span<Value> output) const {
        assert(ids.size() == output.size());
        std::ranges::transform(ids, output.begin(), [this](EntityId id) { return get(id); });
    }
    void scatter(std::span<EntityId const> ids, std::span<Value const> input) {
        assert(ids.size() == input.size());
        auto const count{ids.size()};
        for (std::size_t i{}; i < count; ++i) {
            get(ids[i]) = input[i];
        }
    }
  private:
    EnumArray<std::pmr::vector<Value>, EntityType> values_;
};
using DirectHealthTable = DirectHullTable<Health>;
using DirectTeamTable = DirectHullTable<Team>;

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

    void gather(EntityRuns const& batch,
                EntityTypeRun run,
                vectors3f::ConstView positions,
                vectors3f::ConstView velocities,
                vectors3f::View output,
                vectors3f::View speeds,
                std::span<std::uint8_t> found) const;
    void scatter(std::span<EntityId const> ids,
                 IndexSpan range,
                 vectors3f::ConstView positions,
                 vectors3f::ConstView velocities,
                 motion::CompactView destination) const;

    void append(std::span<EntityId const> ids, std::uint32_t first) {
        for (auto const id : ids) {
            assert(id.index() == positions_.size());
            positions_.push_back(first++);
        }
    }
    void retire(auto& owner,
                std::span<EntityId const> victims,
                std::pmr::memory_resource& scratch,
                auto compact) {
        auto const ids{owner.const_view().entity_ids()};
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
        compact(removed);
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

template <typename Columns>
struct SpatialBlock {
    explicit SpatialBlock(std::pmr::memory_resource& memory)
        : data{memory}
        , order{memory} {}
    void append(std::span<EntityId const> ids) {
        order.append(ids, data.num());
        data.add_defaulted(static_cast<std::uint32_t>(ids.size()));
    }
    auto view(this auto& self) { return self.data.view(); }
    Columns data;
    DenseOrder order;
};

template <typename Columns, auto const& Members>
class PartitionedTable {
  public:
    explicit PartitionedTable(std::pmr::memory_resource& memory)
        : columns_{make_enum_array<EntityType>([&memory] { return Columns{memory}; })} {}
    auto block(this auto& self, EntityType type) -> auto& {
        assert(std::ranges::find(Members, type) != Members.end());
        return self.columns_[type];
    }
    void for_each_block(this auto& self, auto visit) {
        for (auto const type : Members) {
            auto& block{self.columns_[type]};
            auto const columns{block.view()};
            if (!columns.is_empty()) {
                visit(columns);
            }
        }
    }
  private:
    EnumArray<Columns, EntityType> columns_;
};

using MotionTable = PartitionedTable<SpatialBlock<Motion>, entity_type_moving_values>;
using StationaryTable = PartitionedTable<SpatialBlock<Vectors3f>, entity_type_stationary_values>;
using FixedOrientationTable = PartitionedTable<Quaternion4fs, entity_type_fixed_orientation_values>;
}
