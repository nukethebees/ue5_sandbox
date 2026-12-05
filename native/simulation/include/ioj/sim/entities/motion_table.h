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
    using Value = std::conditional_t<N == 4, Quaternion4d, Vector3d>;

    [[nodiscard]] auto operator[](EntityId id) const -> Value const {
        assert(id.entity_type() == type && id.index() < rows.size());
        auto const row{rows[id.index()]};
        assert(row < columns[0].size());
        Value result{};
        for (std::size_t axis{}; axis < N; ++axis) {
            result[axis] = columns[axis][row];
        }
        return result;
    }

    void set(EntityId id, Value value) const
        requires (!std::is_const_v<Scalar>)
    {
        assert(id.entity_type() == type && id.index() < rows.size());
        auto const row{rows[id.index()]};
        assert(row < columns[0].size());
        for (std::size_t axis{}; axis < N; ++axis) {
            columns[axis][row] = static_cast<Scalar>(value[axis]);
        }
    }

    EntityType type{};
    std::span<std::uint32_t const> rows;
    std::array<std::span<Scalar>, N> columns;
};

template <MotionField Field>
class MotionTable : public EntityTableOperations {
    static constexpr std::size_t components{Field == MotionField::Orientation ? 4 : 3};
    using Scalar = std::conditional_t<Field == MotionField::Orientation, float, double>;
    using Column = std::pmr::vector<Scalar>;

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
            }()}
            , projection{memory} {}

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
        Vectors3f projection;
    };

  public:
    using view_type = MotionView<Scalar, components>;
    using const_view_type = MotionView<Scalar const, components>;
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
            store.values[axis].push_back(static_cast<Scalar>(value[axis]));
        }
    }

    // Apply the owner's swap removals before publishing the float projection.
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

        if constexpr (Field != MotionField::Orientation) {
            store.projection.set_num(count);
            auto const out{store.projection.view().resolve()};
            for (std::uint32_t row{}; row < count; ++row) {
                out.set(row,
                        Vector3f{store.values[0][row], store.values[1][row], store.values[2][row]});
            }
        }
    }

    auto rows(EntityType type) const {
        if constexpr (Field == MotionField::Orientation) {
            return storage_[type].columns();
        } else {
            return storage_[type].projection.const_view().resolve();
        }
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
  public:
    explicit OrientationTable(std::pmr::memory_resource& memory)
        : Base{memory}
        , planned_ids_{&memory}
        , planned_rotations_{&memory} {}

    void plan(EntityId id, Quaternion4d rotation) {
        planned_ids_.push_back(id);
        planned_rotations_.emplace_back(rotation);
    }

    void commit_planned() {
        auto const count{planned_ids_.size()};
        for (std::size_t row{}; row < count; ++row) {
            auto const id{planned_ids_[row]};
            static_cast<Base&>(*this)
                .view(id.entity_type())
                .set(id, Quaternion4d{planned_rotations_[row]});
        }
        planned_ids_.clear();
        planned_rotations_.clear();
    }

  private:
    using Base::view;
    std::pmr::vector<EntityId> planned_ids_;
    std::pmr::vector<Quaternion4f> planned_rotations_;
};

void integrate_motion(EntityTables& tables, double dt);
}
