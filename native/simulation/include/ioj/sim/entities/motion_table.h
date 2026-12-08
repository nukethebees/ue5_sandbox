#pragma once

#include <ioj/enum_array.h>
#include <ioj/quaternion.h>
#include <ioj/sim/entities/entity_identity_layout.h>
#include <ioj/sim/entities/entity_table_operations.h>
#include <ioj/vectors3f.h>

#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory_resource>
#include <span>
#include <type_traits>
#include <utility>
#include <vector>

namespace ioj::sim {
struct EntityTables;
enum class MotionField { Location, Velocity, Orientation };

template <typename Scalar, std::size_t N>
struct MotionView {
    using Value = std::conditional_t<N == 4, Quaternion4f, Vector3f>;

    [[nodiscard]] auto row_for(EntityId id) const -> std::uint32_t {
        assert(id.entity_type() == type && id.index() < rows.size());
        auto const row{rows[id.index()]};
        assert(row < columns[0].size());
        return row;
    }

    [[nodiscard]] auto operator[](EntityId id) const -> Value {
        auto const row{row_for(id)};
        Value result{};
        for (std::size_t axis{}; axis < N; ++axis) {
            result[axis] = columns[axis][row];
        }
        return result;
    }

    void set(EntityId id, Value value) const
        requires (!std::is_const_v<Scalar>)
    {
        auto const row{row_for(id)};
        for (std::size_t axis{}; axis < N; ++axis) {
            columns[axis][row] = value[axis];
        }
    }

    EntityType type{};
    std::span<std::uint32_t const> rows;
    std::array<std::span<Scalar>, N> columns;
};

template <MotionField Field>
class MotionTable : public EntityTableOperations {
    static constexpr std::size_t components{Field == MotionField::Orientation ? 4 : 3};
    using Column = std::pmr::vector<float>;

    struct Storage {
        explicit Storage(std::pmr::memory_resource& memory)
            : ids{&memory}
            , row_for_slot{&memory}
            , values{[&memory] {
                if constexpr (components == 4) {
                    return std::array{
                        Column{&memory}, Column{&memory}, Column{&memory}, Column{&memory}};
                } else {
                    return std::array{Column{&memory}, Column{&memory}, Column{&memory}};
                }
            }()} {}

        auto columns(this auto& self) {
            std::array<decltype(std::span{self.values.front()}), components> result;
            for (std::size_t axis{}; axis < components; ++axis) {
                result[axis] = self.values[axis];
            }
            return result;
        }

        std::pmr::vector<EntityId> ids;
        std::pmr::vector<std::uint32_t> row_for_slot;
        std::array<Column, components> values;
    };

  public:
    using view_type = MotionView<float, components>;
    using const_view_type = MotionView<float const, components>;
    using Value = typename view_type::Value;

    explicit MotionTable(std::pmr::memory_resource& memory)
        : storage_{make_enum_array<EntityType>([&memory] { return Storage{memory}; })} {}

    static constexpr auto is_supported_type(EntityType type) -> bool {
        return Field != MotionField::Velocity || type == EntityType::PlayerShip ||
               type == EntityType::CapitalShip || type == EntityType::Fighter ||
               type == EntityType::RepairCraft || type == EntityType::Transport ||
               type == EntityType::Missile;
    }

    void initialise(EntityId id, Value value = {}) {
        assert(is_entity_identity_offset(id) && is_supported_type(id.entity_type()));
        auto& store{storage_[id.entity_type()]};
        assert(id.index() == store.row_for_slot.size());
        store.row_for_slot.push_back(static_cast<std::uint32_t>(store.ids.size()));
        store.ids.push_back(id);
        for (std::size_t axis{}; axis < components; ++axis) {
            store.values[axis].push_back(value[axis]);
        }
    }

    // Keep motion rows in the same order as the owner's live entities after swap removal.
    void gather(EntityType type, std::span<EntityId const> ids) {
        auto& store{storage_[type]};
        auto const count{static_cast<std::uint32_t>(ids.size())};
        assert(count <= store.ids.size());
        if (count != store.ids.size()) {
            for (std::uint32_t row{}; row < count; ++row) {
                auto const id{ids[row]};
                auto const source{store.row_for_slot[id.index()]};
                if (source != row) {
                    store.row_for_slot[store.ids[row].index()] = source;
                    store.row_for_slot[id.index()] = row;
                    std::swap(store.ids[source], store.ids[row]);
                    for (auto& column : store.values) {
                        std::swap(column[source], column[row]);
                    }
                }
            }
            for (auto id : std::span{store.ids}.subspan(count)) {
                store.row_for_slot[id.index()] = std::numeric_limits<std::uint32_t>::max();
            }
            store.ids.resize(count);
            for (auto& column : store.values) {
                column.resize(count);
            }
        }
    }

    auto rows(EntityType type) const {
        auto const columns{storage_[type].columns()};
        if constexpr (Field == MotionField::Orientation) {
            return columns;
        } else {
            return vectors3f::ConstView{columns[0], columns[1], columns[2]};
        }
    }

    auto mutable_rows(EntityType type)
        requires (Field == MotionField::Velocity)
    {
        auto const columns{storage_[type].columns()};
        return vectors3f::View{columns[0], columns[1], columns[2]};
    }

  private:
    friend struct EntityTableOperations;
    template <typename Self, typename Func>
    decltype(auto) with_columns(this Self& self, EntityType type, Func&& func) {
        auto& store{self.storage_[type]};
        return std::forward<Func>(func)(std::span<std::uint32_t const>{store.row_for_slot},
                                        store.columns());
    }

    EnumArray<Storage, EntityType> storage_;
};

using LocationTable = MotionTable<MotionField::Location>;
using VelocityTable = MotionTable<MotionField::Velocity>;
class OrientationTable : public MotionTable<MotionField::Orientation> {
    using Base = MotionTable<MotionField::Orientation>;
    struct Planned {
        explicit Planned(std::pmr::memory_resource& memory)
            : rows{&memory}
            , rotations{&memory} {}
        std::pmr::vector<std::uint32_t> rows;
        std::pmr::vector<Quaternion4f> rotations;
    };
  public:
    explicit OrientationTable(std::pmr::memory_resource& memory)
        : Base{memory}
        , planned_{make_enum_array<EntityType>([&memory] { return Planned{memory}; })} {}

    void plan(EntityId id, Quaternion4f rotation) {
        auto const type{id.entity_type()};
        plan_row(type, const_view(type).row_for(id), rotation);
    }

    // Rows stay stable from Action through the motion commit, before Resolution removes entities.
    void plan_row(EntityType type, std::uint32_t row, Quaternion4f rotation) {
        planned_[type].rows.push_back(row);
        planned_[type].rotations.push_back(rotation);
    }

    void commit_planned() {
        for (auto const type : EnumTraits<EntityType>::values) {
            auto& batch{planned_[type]};
            auto const columns{view(type).columns};
            auto const count{batch.rows.size()};
            for (std::size_t i{}; i < count; ++i) {
                auto const row{batch.rows[i]};
                for (std::size_t axis{}; axis < 4; ++axis) {
                    columns[axis][row] = batch.rotations[i][axis];
                }
            }
            batch.rows.clear();
            batch.rotations.clear();
        }
    }

  private:
    using Base::view;
    EnumArray<Planned, EntityType> planned_;
};

void integrate_motion(EntityTables& tables, float dt);
}
