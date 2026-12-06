#pragma once

#include <ioj/enum_array.h>
#include <ioj/points.h>
#include <ioj/settings/entity_geometry.h>
#include <ioj/sim/beam_segment.h>
#include <ioj/sim/entities/entity_id.h>
#include <ioj/sim/entities/entity_identity_layout.h>
#include <ioj/sim/infrastructure/economy_settings.h>
#include <ioj/sim/infrastructure/resource_type.h>
#include <ioj/team_array.h>
#include <ioj/vector.h>
#include <ioj/world_aabb.h>

#include <cstddef>
#include <cstdint>
#include <memory_resource>
#include <span>
#include <vector>

namespace ioj::sim {
class DamageQueue;
class InfrastructureEntities;
class LevelReadAccess;
struct EntityTables;
struct SpatialQueryManager;

class Economy {
  public:
    using ResourceTotals = EnumArray<std::uint64_t, Team, ResourceType>;

    struct WorkingRoute {
        EntityId hauler;
        EntityId producer;
        EntityId consumer;
        float round_trip_distance{};
    };
    struct PowerConnection {
        EntityId source;
        EntityId destination;
    };

    Economy(EconomySettings const& settings,
            settings::EntityGeometry const& geometry,
            std::pmr::memory_resource& memory);

    void prepare(LevelReadAccess level, SpatialQueryManager const& spatial);
    void act(LevelReadAccess level, float dt, EntityTables& tables, TeamArray<TeamPoints>& points);
    void damage_links(SpatialQueryManager const& spatial, DamageQueue& damage) const;
    auto powered(EntityId entity) const -> bool;
    auto turret_power_changed(EntityId turret) const -> bool;
    auto stored_quantity(EntityId building) const -> std::uint32_t;
    auto resource_totals(InfrastructureEntities const& infrastructure) const -> ResourceTotals;
    auto working_routes() const -> std::span<WorkingRoute const> { return working_routes_; }
    auto power_connections() const -> std::span<PowerConnection const> { return links_; }
    auto generator_hops(EntityId node) const -> std::uint32_t;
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
    struct BuildingDock {
        Vector3d position{};
        ResourceType resource_type{};
        EntityId matched_consumer;
        float round_trip_distance{};
        std::size_t open_assignments{};
    };
    struct Route {
        enum class Cargo : std::uint8_t { Empty, Loaded };

        EntityId producer;
        EntityId consumer;
        Cargo cargo{};
        ResourceType cargo_type{};
    };
    enum class Allocation { Current, Requested };

    void connect(EntityId source, EntityId destination, Team team, Vector3f start, Vector3f end);
    void propagate_power(std::span<EntityId const> nodes);
    void rebuild_power(LevelReadAccess level);
    auto nearest_consumer(Team team, ResourceType resource, Vector3d origin) const -> EntityId;
    void match_buildings(LevelReadAccess level);
    void allocate_transports(LevelReadAccess level);
    void run_transports(LevelReadAccess level,
                        float dt,
                        EntityTables& tables,
                        TeamArray<TeamPoints>& points);

    EconomySettings settings_;
    PowerSockets generator_sockets_;
    PowerSockets relay_sockets_;
    EnumArray<Vector3f, EntityType> sockets_{};
    Vector3f dock_{};
    std::pmr::vector<PowerConnection> links_;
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
    std::pmr::vector<std::uint32_t> stored_quantities_;
    std::pmr::vector<BuildingDock> docks_;
    EnumArray<std::pmr::vector<EntityId>, Team, ResourceType> consumers_;
    TeamArray<std::pmr::vector<EntityId>> matched_producers_;
    std::pmr::vector<Route> routes_;
    std::pmr::vector<WorkingRoute> working_routes_;
    Allocation allocation_{Allocation::Current};
    std::pmr::vector<std::uint64_t> adjacency_;
    std::pmr::vector<std::uint64_t> reached_;
    std::pmr::vector<std::uint64_t> frontier_;
    std::pmr::vector<std::uint64_t> pending_;
    std::pmr::vector<std::uint32_t> generator_hops_;
    std::pmr::vector<Vector3f> node_inputs_;
    std::pmr::vector<Vector3f> node_outputs_;
};
}
