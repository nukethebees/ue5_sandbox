#include <ioj/sim/mines/mines.h>

#include <ioj/sim/entities/entity_ledger.h>
#include <ioj/sim/entities/entity_tables.h>

#include <algorithm>
#include <cstdint>
#include <span>

namespace ioj::sim {
void Mines::initialise(std::span<Vector3f const> positions,
                       EntityLedger& ledger,
                       EntityTables& tables) {

    auto const count{static_cast<std::uint32_t>(
        std::min<std::size_t>(positions.size(), tables.available(EntityType::Mine, ledger)))};
    if (count == 0) {
        return;
    }

    if (count < entity_ids_.size()) {
        entity_ids_.remove_suffix(entity_ids_.size() - count);
    } else if (count > entity_ids_.size()) {
        entity_ids_.add_defaulted(count - entity_ids_.size());
    }

    ledger.record_spawns(EntityType::Mine, entity_ids_);
    tables.append(EntityType::Mine, entity_ids_[0].index(), count);
    local_rows_.append(entity_ids_, 0);

    auto const shared_locations{tables.locations(EntityType::Mine)};
    auto const first_row{shared_locations.size() - count};
    for (std::uint32_t i{}; i < count; ++i) {
        shared_locations.set(first_row + i, positions[i]);
    }
}

void Mines::commit_removals(EntityTables& tables, std::span<EntityId const> removals) noexcept {
    if (removals.empty()) {
        return;
    }
    tables.remove(removals);
    for (auto const id : removals) {
        auto const tail{entity_ids_[entity_ids_.size() - 1]};
        auto const row{local_rows_.remove(id, tail)};
        entity_ids_[row] = tail;
        entity_ids_.remove_suffix(1);
    }
}
}
