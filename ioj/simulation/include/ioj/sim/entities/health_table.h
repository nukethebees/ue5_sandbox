#pragma once

#include <ioj/enum_range_array.h>
#include <ioj/memory/virtual_array.h>
#include <ioj/require.h>
#include <ioj/sim/entities/entity_id.h>
#include <ioj/sim/entities/entity_type.h>
#include <ioj/sim/entities/health.h>

#include <algorithm>
#include <cstdint>
#include <span>

namespace ioj::sim {
class HealthTable {
  public:
    auto& operator[](this auto& self, EntityId id) noexcept {
        require(is_health_bearing(id.entity_type()), "Entity type has no health");
        return self.arrays_[id.entity_type()][id.index()];
    }

    auto values(this auto& self, EntityType type) noexcept {
        require(is_health_bearing(type), "Entity type has no health");
        return std::span{self.arrays_[type]};
    }

    void append(EntityType type, std::span<Health const> values) {
        require(is_health_bearing(type), "Entity type has no health");
        require(std::ranges::all_of(values, is_alive), "Initial health must be positive");
        arrays_[type].push_back(values);
    }

    void append(EntityType type, std::uint32_t count, Health value) {
        require(is_health_bearing(type), "Entity type has no health");
        require(count == 0 || is_alive(value), "Initial health must be positive");

        auto& array{arrays_[type]};
        require(count <= array.max_size() - array.size(), "Health storage exhausted");
        array.reserve(array.size() + count);

        for (std::uint32_t i{}; i < count; ++i) {
            array.unchecked_push_back(value);
        }
    }

    auto size(EntityType type) const noexcept -> std::uint32_t {
        require(is_health_bearing(type), "Entity type has no health");
        return arrays_[type].size();
    }

  private:
    EnumRangeArray<memory::VirtualArray<Health>, entity_type_health_bearing_range> arrays_;
};
} // namespace ioj::sim
