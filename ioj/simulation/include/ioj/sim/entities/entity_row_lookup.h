#pragma once
#include <ioj/sim/entities/entity_id.h>

#include <cassert>
#include <cstdint>
#include <limits>
#include <memory_resource>
#include <span>
#include <vector>

namespace ioj::sim {
class EntityRowLookup {
  public:
    explicit EntityRowLookup(std::pmr::memory_resource& memory)
        : rows_{&memory} {}

    void append(std::span<EntityId const> ids, std::uint32_t first_row) {
        if (ids.empty()) {
            return;
        }
        // The ledger issues consecutive IDs in each spawn batch.
        rows_.resize(ids.back().index() + 1, missing_row);
        for (auto const id : ids) {
            rows_[id.index()] = first_row++;
        }
    }

    auto operator[](EntityId id) const -> std::uint32_t {
        auto const row{rows_[id.index()]};
        assert(row != missing_row);
        return row;
    }

    auto remove(EntityId id, EntityId tail) -> std::uint32_t {
        auto const row{(*this)[id]};
        rows_[tail.index()] = row;
        rows_[id.index()] = missing_row;
        return row;
    }

  private:
    static constexpr auto missing_row{std::numeric_limits<std::uint32_t>::max()};
    std::pmr::vector<std::uint32_t> rows_;
};
}
