#pragma once

#include <ioj/enum_array.h>
#include <ioj/points.h>
#include <ioj/settings/entity_geometry.h>
#include <ioj/sim/beam_segment.h>
#include <ioj/sim/entities/entity_id.h>
#include <ioj/sim/entities/entity_identity_layout.h>
#include <ioj/sim/infrastructure/economy_settings.h>
#include <ioj/team_array.h>
#include <ioj/world_aabb.h>

#include <cstddef>
#include <cstdint>
#include <memory_resource>
#include <span>
#include <vector>

namespace ioj::sim {
class DamageQueue;
class LevelReadAccess;
struct EntityTables;
struct SpatialQueryManager;

class Economy {
  public:
    Economy(EconomySettings const& settings,
            settings::EntityGeometry const& geometry,
            std::pmr::memory_resource& memory);

    void prepare(LevelReadAccess level, SpatialQueryManager const& spatial);
    void act(LevelReadAccess level, float dt, EntityTables& tables, TeamArray<TeamPoints>& points);
    void damage_links(SpatialQueryManager const& spatial, DamageQueue& damage) const;
    auto powered(EntityId entity) const -> bool;
    auto turret_power_changed(EntityId turret) const -> bool;
    auto supplied_count(EntityId node) const -> std::uint32_t {
        return supplied_counts_[node.index()];
    }
    auto settings() const -> EconomySettings const& { return settings_; }
    auto network_links() const -> std::span<BeamSegment const> {
        return std::span{beams_}.first(network_link_count_);
    }
    auto turret_supply_links() const -> std::span<BeamSegment const> {
        return std::span{beams_}.subspan(network_link_count_);
    }

  private:
    struct PowerSockets {
        Vector3f in;
        Vector3f out;
    };
    struct Link {
        EntityId source;
        EntityId destination;
    };
    struct Route {
        enum class Cargo : std::uint8_t { Empty, Loaded };

        EntityId producer;
        EntityId consumer;
        Cargo cargo{};
    };
    void connect(EntityId source, EntityId destination, Team team, Vector3f start, Vector3f end);
    void propagate_power();
    void rebuild_power(LevelReadAccess level);
    void run_transports(LevelReadAccess level,
                        float dt,
                        EntityTables& tables,
                        TeamArray<TeamPoints>& points);

    EconomySettings settings_;
    PowerSockets generator_sockets_;
    PowerSockets relay_sockets_;
    EnumArray<Vector3f, EntityType> sockets_{};
    Vector3f dock_{};
    std::pmr::vector<Link> links_;
    std::pmr::vector<BeamSegment> beams_;
    std::size_t network_link_count_{};
    std::pmr::vector<std::uint32_t> supplied_counts_;
    EnumArray<std::pmr::vector<std::uint64_t>, EntityType> powered_;
    EntityTypeSizes graph_issued_{};
    EntityTypeSizes graph_live_{};
    std::pmr::vector<std::uint64_t> previous_turrets_;
    std::pmr::vector<std::uint64_t> changed_turrets_;
    EnumArray<std::pmr::vector<WorldAABB>, EntityType> starting_bounds_;
    std::pmr::vector<double> production_elapsed_;
    std::pmr::vector<Route> routes_;
    std::pmr::vector<std::uint64_t> adjacency_;
    std::pmr::vector<std::uint64_t> reached_;
    std::pmr::vector<std::uint64_t> frontier_;
    std::pmr::vector<std::uint64_t> pending_;
    std::pmr::vector<std::uint32_t> generator_hops_;
    std::pmr::vector<Vector3f> node_inputs_;
    std::pmr::vector<Vector3f> node_outputs_;
};
}
