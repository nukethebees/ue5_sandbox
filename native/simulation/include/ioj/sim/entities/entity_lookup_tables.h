#pragma once

#include <ioj/sim/entities/entity_lookup_table.h>
#include <ioj/sim/entities/entity_type_runs.h>

namespace ioj::sim {
// Resolve stable entity IDs to current row handles.
class EntityLookupTables {
  public:
    explicit EntityLookupTables(
        std::pmr::memory_resource& memory = *std::pmr::get_default_resource())
        : tables_{{EntityLookupTable{EntityType::PlayerShip, &memory},
                   EntityLookupTable{EntityType::Turret, &memory},
                   EntityLookupTable{EntityType::CapitalShip, &memory},
                   EntityLookupTable{EntityType::Fighter, &memory},
                   EntityLookupTable{EntityType::Mine, &memory},
                   EntityLookupTable{EntityType::Missile, &memory}}} {}

    [[nodiscard]] auto for_type(EntityType const type) -> EntityLookupTable& {
        assert(is_valid(type));
        return tables_[type];
    }

    [[nodiscard]] auto for_type(EntityType const type) const -> EntityLookupTable const& {
        assert(is_valid(type));
        return tables_[type];
    }

    [[nodiscard]] auto has_live_handle(EntityId id) const noexcept -> bool {
        assert(id.is_valid());
        auto const handles{for_type(id.entity_type()).entries()};
        assert(id.index() < handles.size());
        return handles[id.index()].is_valid();
    }

    void lookup_handles(SortedEntityBatch const& batch,
                        std::span<EntityInstanceHandle> output) const {
        assert(output.size() == batch.ids.size());
        std::ranges::fill(output, EntityInstanceHandle{});
        for (auto const& run : batch.groups.populated()) {
            auto const handles{for_type(run.type).entries()};
            auto const end{run.rows.end()};
            for (auto i{run.rows.offset}; i < end; ++i) {
                auto const slot{batch.ids[i].index()};
                if (slot < handles.size()) {
                    output[batch.output_row(i)] = handles[slot];
                }
            }
        }
    }
  private:
    EnumArray<EntityLookupTable, EntityType> tables_;
};
}
