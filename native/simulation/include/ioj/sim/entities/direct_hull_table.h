#pragma once

#include <ioj/enum_array.h>
#include <ioj/levels/team.h>
#include <ioj/sim/entities/entity_id.h>
#include <ioj/sim/entities/health.h>

#include <algorithm>
#include <cassert>
#include <memory_resource>
#include <span>
#include <vector>

namespace ioj::sim {
template <typename Value>
class DirectHullTable {
  public:
    explicit DirectHullTable(std::pmr::memory_resource& memory)
        : values_{
              make_enum_array<EntityType>([&memory] { return std::pmr::vector<Value>{&memory}; })} {
    }

    void append(EntityType type, std::span<EntityId const> ids, std::span<Value const> initial) {
        assert(is_hull(type) && type != EntityType::PlayerShip);
        assert(initial.size() == ids.size());
        auto& values{values_[type]};
        assert(ids.empty() || ids.front().index() == values.size());
        values.insert(values.end(), initial.begin(), initial.end());
    }
    void append(EntityType type, std::span<EntityId const> ids, Value initial) {
        assert(is_hull(type) && type != EntityType::PlayerShip);
        auto& values{values_[type]};
        assert(ids.empty() || ids.front().index() == values.size());
        values.insert(values.end(), ids.size(), initial);
    }
    auto columns(EntityType type) const -> std::span<Value const> { return values_[type]; }
    auto get(this auto& self, EntityId id) -> decltype(auto) {
        auto& values{self.values_[id.entity_type()]};
        assert(id.index() < values.size());
        return (values[id.index()]);
    }
    void gather(std::span<EntityId const> ids, std::span<Value> output) const {
        assert(ids.size() == output.size());
        std::ranges::transform(ids, output.begin(), [this](EntityId id) { return get(id); });
    }
    void scatter(std::span<EntityId const> ids, std::span<Value const> input) {
        assert(ids.size() == input.size());
        auto const count{ids.size()};
        for (std::size_t i{}; i < count; ++i) {
            get(ids[i]) = input[i];
        }
    }
  private:
    EnumArray<std::pmr::vector<Value>, EntityType> values_;
};
using DirectHealthTable = DirectHullTable<Health>;
using DirectTeamTable = DirectHullTable<Team>;
} // namespace ioj::sim
