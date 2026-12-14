#pragma once

#include <ioj/enum_array.h>
#include <ioj/settings/entity_limits.h>
#include <ioj/sim/entities/entity_id_columns.h>
#include <ioj/sim/entities/entity_identity_layout.h>
#include <ioj/sim/entities/fixed_orientations_columns.h>
#include <ioj/sim/entities/motion_columns.h>
#include <ioj/sim/entities/stationary_locations_columns.h>
#include <ioj/sim/entities/turning_orientations_columns.h>

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <memory_resource>
#include <span>

namespace ioj::sim {
template <typename Columns, auto const& Types>
class EntityPartitionedTable {
  public:
    using View = typename Columns::template resolved_view_for<false>;
    using ConstView = typename Columns::template resolved_view_for<true>;

    EntityPartitionedTable(std::pmr::memory_resource& memory, settings::EntityLimits const& limits)
        : columns_{memory} {
        auto const capacities{concurrent_capacities(limits)};
        std::uint32_t total{};
        for (auto const type : Types) {
            chunks_[type] = {.offset = total, .capacity = capacities[type]};
            total += capacities[type];
        }
        columns_.set_num(total);
    }

    auto available(EntityType type) const -> std::uint32_t {
        auto const& chunk{chunks_[type]};
        return chunk.capacity - chunk.size;
    }

    auto view(this auto& self, EntityType type) {
        auto const& chunk{self.chunks_[type]};
        return self.columns_.view(chunk.offset, chunk.size).resolve();
    }

    auto append(EntityType type, std::size_t count) -> std::uint32_t {
        assert(count <= available(type));
        auto& chunk{chunks_[type]};
        auto const first{chunk.size};
        chunk.size += static_cast<std::uint32_t>(count);
        return first;
    }

    void remove_at_swap(EntityType type, std::uint32_t row) {
        auto& chunk{chunks_[type]};
        assert(row < chunk.size);
        auto const tail{--chunk.size};
        if (row != tail) {
            columns_.copy_elements(chunk.offset + row, columns_, chunk.offset + tail, 1);
        }
    }

  private:
    struct Chunk {
        std::uint32_t offset{};
        std::uint32_t size{};
        std::uint32_t capacity{};
    };

    EnumArray<Chunk, EntityType> chunks_{};
    Columns columns_;
};

using EntityIdTable = EntityPartitionedTable<EntityIdColumns, EnumTraits<EntityType>::values>;
using MotionTable = EntityPartitionedTable<MotionColumns, entity_type_moving_values>;
using StationaryLocationsTable =
    EntityPartitionedTable<StationaryLocationsColumns, entity_type_stationary_values>;
using TurningOrientationsTable =
    EntityPartitionedTable<TurningOrientationsColumns, entity_type_turning_values>;
using FixedOrientationsTable =
    EntityPartitionedTable<FixedOrientationsColumns, entity_type_fixed_orientation_values>;
} // namespace ioj::sim
