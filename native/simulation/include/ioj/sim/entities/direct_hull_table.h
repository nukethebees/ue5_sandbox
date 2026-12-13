#pragma once

#include <ioj/enum_array.h>
#include <ioj/levels/team.h>
#include <ioj/sim/entities/entity_id.h>
#include <ioj/sim/entities/entity_runs.h>
#include <ioj/sim/entities/health.h>

#include <cassert>
#include <cstdint>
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

    void add_defaulted(EntityType type, std::span<EntityId const> ids) {
        assert(is_hull(type) && type != EntityType::PlayerShip);
        auto& values{values_[type]};
        assert(ids.empty() || ids.front().index() == values.size());
        values.resize(values.size() + ids.size());
    }

    auto columns(EntityType type) const -> std::span<Value const> { return values_[type]; }
    auto get(this auto& self, EntityId id) -> decltype(auto) {
        auto& values{self.values_[id.entity_type()]};
        assert(id.index() < values.size());
        return (values[id.index()]);
    }
    void gather(EntityTypeRun const& run, std::span<Value> output) const {
        auto const source{columns(run.type)};
        auto const end{static_cast<std::uint32_t>(run.ids.size())};
        for (std::uint32_t i{}; i < end; ++i) {
            auto const slot{run.ids[i].index()};
            output[run.caller_index(i)] = slot < source.size() ? source[slot] : Value{};
        }
    }

    void scatter(EntityRuns const& batch, std::span<Value const> input) {
        assert(batch.ids.size() == input.size());
        for (auto const& run : batch.populated()) {
            assert(is_hull(run.type) && run.type != EntityType::PlayerShip);
            auto const destination{bind(run.type)};
            auto const end{static_cast<std::uint32_t>(run.ids.size())};
            for (std::uint32_t i{}; i < end; ++i) {
                destination(run.ids[i]) = input[run.caller_index(i)];
            }
        }
    }

    void fill(EntityType type, std::span<EntityId const> ids, Value value) {
        auto& destination{values_[type]};
        for (auto const id : ids) {
            destination[id.index()] = value;
        }
    }

    auto bind(this auto& self, EntityType type) {
        auto const values{std::span{self.values_[type]}};
        return [values](EntityId id) -> decltype(auto) {
            assert(id.index() < values.size());
            return values[id.index()];
        };
    }
  private:
    EnumArray<std::pmr::vector<Value>, EntityType> values_;
};
using DirectHealthTable = DirectHullTable<Health>;
using DirectTeamTable = DirectHullTable<Team>;
} // namespace ioj::sim
