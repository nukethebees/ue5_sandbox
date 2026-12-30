#pragma once
#include <ioj/sim/entities/entity_id.h>
#include <ioj/virtual_array.h>

#include <algorithm>
#include <cassert>
#include <cstdint>
#include <limits>
#include <span>

namespace ioj::sim {
class EntityRowLookup {
  public:
    void append(std::span<EntityId const> ids, std::uint32_t first_row) noexcept {
        if (ids.empty()) {
            return;
        }
        // The ledger issues consecutive IDs in each spawn batch.
        auto const first{ids.front().index()};
        assert(first >= rows_.size());
        std::ranges::fill(rows_.add_uninitialised(first - rows_.size()), missing_row);
        for (auto& row : rows_.add_uninitialised(static_cast<std::uint32_t>(ids.size()))) {
            row = first_row++;
        }
    }

    auto operator[](EntityId id) const noexcept -> std::uint32_t {
        auto const row{rows_[id.index()]};
        assert(row != missing_row);
        return row;
    }

    auto remove(EntityId id, EntityId tail) noexcept -> std::uint32_t {
        auto const row{(*this)[id]};
        rows_[tail.index()] = row;
        rows_[id.index()] = missing_row;
        return row;
    }

  private:
    static constexpr auto missing_row{std::numeric_limits<std::uint32_t>::max()};
    VirtualArray<std::uint32_t> rows_;
};
}
