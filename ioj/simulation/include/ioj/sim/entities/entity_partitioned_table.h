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
template <typename Columns, auto includes>
class EntityPartitionedTable {
  public:
    using View = typename Columns::template resolved_view_for<false>;
    using ConstView = typename Columns::template resolved_view_for<true>;

    EntityPartitionedTable(std::pmr::memory_resource& memory, settings::EntityLimits const& limits)
        : columns_{memory} {
        auto const capacities{concurrent_capacities(limits)};
        std::uint32_t total{};
        for (auto const type : EnumTraits<EntityType>::values) {
            if (!includes(type)) {
                continue;
            }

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

inline constexpr auto all_entity_types{[](EntityType) { return true; }};
inline constexpr auto stationary_location_types{[](EntityType type) { return !is_moving(type); }};

using EntityIdTable = EntityPartitionedTable<EntityIdColumns, all_entity_types>;
using MotionTable = EntityPartitionedTable<MotionColumns, is_moving>;
using StationaryLocationsTable =
    EntityPartitionedTable<StationaryLocationsColumns, stationary_location_types>;
using TurningOrientationsTable = EntityPartitionedTable<TurningOrientationsColumns, is_turning>;
using FixedOrientationsTable =
    EntityPartitionedTable<FixedOrientationsColumns, is_fixed_orientation>;
} // namespace ioj::sim
