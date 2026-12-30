#pragma once

#include <ioj/enum_range_array.h>
#include <ioj/sim/entities/entity_id.h>
#include <ioj/sim/entities/entity_type.h>
#include <ioj/sim/entities/health_type.h>
#include <ioj/virtual_array.h>

#include <algorithm>
#include <cassert>
#include <cstdint>
#include <span>

namespace ioj::sim {
class HealthTable {
  public:
    auto& operator[](this auto& self, EntityId id) noexcept {
        return self.arrays_[id.entity_type()][id.index()];
    }

    auto values(this auto& self, EntityType type) noexcept { return std::span{self.arrays_[type]}; }

    void append(EntityType type, std::span<Health const> values) noexcept {
        assert(std::ranges::all_of(values, &Health::is_alive));
        arrays_[type].push_back(values);
    }

    void append(EntityType type, std::uint32_t count, Health value) noexcept {
        assert(count == 0 || value.is_alive());

        auto& array{arrays_[type]};
        assert(count <= array.max_size() - array.size());
        array.reserve(array.size() + count);

        for (std::uint32_t i{}; i < count; ++i) {
            array.unchecked_push_back(value);
        }
    }

    auto size(EntityType type) const noexcept -> std::uint32_t { return arrays_[type].size(); }

  private:
    EnumRangeArray<VirtualArray<Health>, entity_type_health_bearing_range> arrays_;
};
} // namespace ioj::sim
