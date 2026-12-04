#pragma once

#include <ioj/enum_array.h>
#include <ioj/sim/entities/entity_identity_layout.h>
#include <ioj/sim/entities/entity_table_operations.h>
#include <ioj/vectors3f.h>

#include <cassert>
#include <cstdint>
#include <memory_resource>
#include <span>
#include <utility>
#include <vector>

namespace ioj::sim {
enum class MotionField { Location, Velocity };

template <typename Value>
struct MotionView {
    auto operator[](EntityId id) const -> Value& {
        assert(id.entity_type() == type && id.index() < slots.size());
        return slots[id.index()];
    }

    EntityType type;
    std::span<Value> slots;
};

template <MotionField Field>
class MotionTable : public EntityTableOperations {
  public:
    using view_type = MotionView<Vector3d>;
    using const_view_type = MotionView<Vector3d const>;

    explicit MotionTable(std::pmr::memory_resource& memory)
        : slots_{make_enum_array<EntityType>(
              [&memory] { return std::pmr::vector<Vector3d>{&memory}; })}
        , rows_{make_enum_array<EntityType>([&memory] { return Vectors3f{memory}; })} {}

    static constexpr auto is_supported_type(EntityType type) -> bool {
        return Field == MotionField::Location || type == EntityType::PlayerShip ||
               type == EntityType::CapitalShip || type == EntityType::Fighter ||
               type == EntityType::RepairCraft;
    }

    void initialise(EntityId id, Vector3d value = {}) {
        assert(is_entity_identity_offset(id) && is_supported_type(id.entity_type()));
        auto& slots{slots_[id.entity_type()]};
        assert(id.index() == slots.size());
        slots.push_back(value);
    }

    // Dense float columns are a read-only projection for batch kernels and presentation.
    void gather(EntityType type, std::span<EntityId const> ids) {
        auto& rows{rows_[type]};
        auto const count{static_cast<std::uint32_t>(ids.size())};
        rows.set_num(count);
        auto const out{rows.view().resolve()};
        auto const values{const_view(type)};
        for (std::uint32_t row{}; row < count; ++row) {
            out.set(row, Vector3f{values[ids[row]]});
        }
    }

    auto rows(EntityType type) const -> vectors3f::ConstView {
        return rows_[type].const_view().resolve();
    }

  private:
    friend struct EntityTableOperations;
    template <typename Self, typename Func>
    decltype(auto) with_columns(this Self& self, EntityType type, Func&& func) {
        return std::forward<Func>(func)(std::span{self.slots_[type]});
    }

    EnumArray<std::pmr::vector<Vector3d>, EntityType> slots_;
    EnumArray<Vectors3f, EntityType> rows_;
};

using LocationTable = MotionTable<MotionField::Location>;
using VelocityTable = MotionTable<MotionField::Velocity>;
}
