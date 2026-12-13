#pragma once
#include <ioj/sim/entities/simulation_tables.h>

#include <cassert>
#include <span>

namespace ioj::sim {
template <typename Value>
struct HealthBlock {
    EntityType type{};
    std::span<HealthRow const> rows;
    std::span<Value> healths;

    auto health(EntityId id) const -> Value& {
        assert(id.entity_type() == type && id.index() < rows.size());
        auto const row{rows[id.index()]};
        assert(row.is_valid());
        return healths[row.index()];
    }
    void copy_to(std::span<EntityId const> ids, std::span<Health> output) const {
        assert(output.size() == ids.size());
        auto const count{ids.size()};
        for (std::size_t i{}; i < count; ++i) {
            output[i] = health(ids[i]);
        }
    }
};
using HealthView = HealthBlock<Health>;
using HealthConstView = HealthBlock<Health const>;
}
