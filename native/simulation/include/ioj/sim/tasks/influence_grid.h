#pragma once

#include <ioj/settings/influence_grid.h>
#include <ioj/sim/tasks/influence_cell.h>
#include <ioj/team_array.h>
#include <ioj/vector.h>

#include <cstddef>
#include <cstdint>
#include <memory_resource>
#include <optional>
#include <span>
#include <vector>

namespace ioj::sim {
class EntityLedger;
struct EntityTables;
}

namespace ioj::sim::tasks {
class InfluenceGrid {
  public:
    using Coordinates = Vector<std::int32_t, 3>;

    explicit InfluenceGrid(std::pmr::memory_resource& memory)
        : values_{&memory} {}

    void initialise(settings::InfluenceGrid const& config);
    void measure(EntityLedger const& ledger, EntityTables const& tables);
    void calculate_influence();
    void commit_force(std::size_t index, Team team, float force);
    void add_guard_demand(std::size_t index, Team team, float force);

    auto settings() const -> settings::InfluenceGrid const& { return settings_; }
    auto cell_count() const -> std::size_t { return cell_count_; }
    auto raw_values() const -> std::span<float const> { return values_; }
    auto field_values(InfluenceField field, std::optional<Team> team = {}) const
        -> std::span<float const> {
        return influence_field_values(values_, cell_count_, field, team);
    }
    auto origin() const -> Vector3d { return origin_; }
    auto cell_size() const -> Vector3d { return Vector3d{settings_.cell_size}; }
    auto dimensions() const -> Coordinates { return dimensions_; }
    auto revision() const -> std::uint64_t { return revision_; }
    auto out_of_volume_count() const -> std::uint32_t { return out_of_volume_count_; }

    auto cell_index(Vector3d position) const -> std::optional<std::size_t>;
    auto index_at(Coordinates coordinates) const -> std::size_t;
    auto cell_coordinates(std::size_t index) const -> Coordinates;
    auto cell_centre(std::size_t index) const -> Vector3d;
    auto contribution_weight(std::size_t source, std::size_t destination) const -> float;
  private:
    auto mutable_field_values(InfluenceField field, std::optional<Team> team = {})
        -> std::span<float>;
    void smooth_axis(std::span<float> values, std::size_t axis) const;

    settings::InfluenceGrid settings_{};
    Vector3d origin_{};
    Coordinates dimensions_{};
    std::pmr::vector<float> values_;
    std::size_t cell_count_{};
    TeamArray<bool> active_teams_{};
    std::uint32_t out_of_volume_count_{};
    std::uint64_t revision_{};
};
}
