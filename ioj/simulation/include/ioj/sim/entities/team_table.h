#pragma once

#include <ioj/enum_range_array.h>
#include <ioj/levels/team.h>
#include <ioj/require.h>
#include <ioj/sim/entities/entity_id.h>
#include <ioj/sim/entities/entity_type.h>
#include <ioj/virtual_array.h>

#include <cstdint>
#include <span>

namespace ioj::sim {
class TeamTable {
  public:
    auto& operator[](this auto& self, EntityId id) noexcept {
        return self.arrays_[id.entity_type()][id.index()];
    }

    auto values(this auto& self, EntityType type) noexcept { return std::span{self.arrays_[type]}; }

    void append(EntityType type, std::span<Team const> values) noexcept {
        arrays_[type].push_back(values);
    }

    void append(EntityType type, std::uint32_t count, Team value) noexcept {
        auto& array{arrays_[type]};
        require(count <= array.max_size() - array.size(), "Team storage exhausted");
        array.reserve(array.size() + count);

        for (std::uint32_t i{}; i < count; ++i) {
            array.unchecked_push_back(value);
        }
    }

    auto size(EntityType type) const noexcept -> std::uint32_t { return arrays_[type].size(); }

  private:
    EnumRangeArray<VirtualArray<Team>, entity_type_team_agent_range> arrays_;
};
} // namespace ioj::sim
