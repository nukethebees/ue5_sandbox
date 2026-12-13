#pragma once

#include <ioj/enum_array.h>
#include <ioj/sim/entities/dense_order.h>
#include <ioj/sim/entities/spatial_columns.h>

#include <algorithm>
#include <cassert>
#include <cstdint>
#include <memory_resource>
#include <span>

namespace ioj::sim {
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
} // namespace ioj::sim
