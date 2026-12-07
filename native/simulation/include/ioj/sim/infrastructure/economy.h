#pragma once

#include <ioj/enum_array.h>
#include <ioj/points.h>
#include <ioj/settings/entity_geometry.h>
#include <ioj/sim/beams/beam_types.h>
#include <ioj/sim/entities/entity_id.h>
#include <ioj/sim/entities/entity_identity_layout.h>
#include <ioj/sim/infrastructure/economy_settings.h>
#include <ioj/sim/infrastructure/resource_type.h>
#include <ioj/team_array.h>
#include <ioj/vector.h>

#include <cstddef>
#include <cstdint>
#include <memory_resource>
#include <optional>
#include <span>
#include <vector>

namespace ioj::sim::beams {
class EnergyBeams;
}

namespace ioj::sim {
class InfrastructureEntities;
class LevelReadAccess;
struct EntityTables;

auto deposit_collection_radius(float configured_radius, settings::EntityGeometry const& geometry)
    -> double;

class Economy {
  public:
    using ResourceTotals = EnumArray<std::uint64_t, Team, ResourceType>;

    struct WorkingRoute {
        EntityId hauler;
        EntityId producer;
        EntityId consumer;
        float round_trip_distance{};
        Vector3d pickup_position{};
    };
    struct PowerConnection {
        EntityId source;
        EntityId destination;
        beams::BeamId beam;
    };
    struct TransportDestination {
        EntityId entity;
        Vector3d position;
        double arrival_range{};
    };

    Economy(EconomySettings const& settings,
            settings::EntityGeometry const& geometry,
            std::pmr::memory_resource& memory);

    void prepare(LevelReadAccess level, beams::EnergyBeams& energy_beams);
    void act(LevelReadAccess level, float dt, EntityTables& tables, TeamArray<TeamPoints>& points);
    auto powered(EntityId entity) const -> bool;
    auto turret_power_changed(EntityId turret) const -> bool;
    auto stored_quantity(EntityId building) const -> std::uint32_t;
    auto resource_totals(InfrastructureEntities const& infrastructure) const -> ResourceTotals;
    auto transit_totals(InfrastructureEntities const& infrastructure) const -> ResourceTotals;
    auto delivered_totals() const -> ResourceTotals const& { return delivered_totals_; }
    auto cargo_source(EntityId hauler) const -> EntityId;
    auto cargo_type(EntityId hauler) const -> ResourceType;
    auto cargo_quantity(EntityId hauler) const -> std::uint32_t;
    auto shipment_value(EntityId hauler) const -> TeamPoints;
    auto collection_radius() const -> double { return collection_radius_; }
    auto transport_destination(EntityId hauler, Vector3d origin) const
        -> std::optional<TransportDestination>;
    auto working_routes() const -> std::span<WorkingRoute const> { return working_routes_; }
    auto power_connections() const -> std::span<PowerConnection const> { return links_; }
    auto generator_hops(EntityId node) const -> std::uint32_t;
    auto supplied_count(EntityId node) const -> std::uint32_t {
        return supplied_counts_[node.index()];
    }
    auto settings() const -> EconomySettings const& { return settings_; }

  private:
    struct PowerSockets {
        Vector3f in;
        Vector3f out;
    };
    struct BuildingDock {
        Vector3d position{};
        ResourceType resource_type{};
    };
    struct TradeSource {
        EntityId id;
        EntityId consumer;
        Vector3d position{};
        float round_trip_distance{};
        std::size_t open_assignments{};
    };
    struct Route {
        EntityId producer;
        EntityId consumer;
        ResourceType pickup_type{};
        EntityId cargo_source;
        ResourceType cargo_type{};
        std::uint32_t cargo_quantity{};
        double mining_fraction{};
    };
    enum class Allocation { Current, Requested };

    void propagate_power(std::span<EntityId const> nodes);
    void rebuild_power(LevelReadAccess level, beams::EnergyBeams& energy_beams);
    auto nearest_consumer(Team team, ResourceType resource, Vector3d origin) const -> EntityId;
    auto deposit_approach(Vector3d centre, Vector3d origin) const -> Vector3d;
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
    double deposit_clearance_{};
    double collection_radius_{};
    std::pmr::vector<PowerConnection> links_;
    std::pmr::vector<PowerConnection> previous_links_;
    std::pmr::vector<std::uint32_t> supplied_counts_;
    EnumArray<std::pmr::vector<std::uint64_t>, EntityType> powered_;
    EntityTypeSizes graph_issued_{};
    EntityTypeSizes graph_live_{};
    std::pmr::vector<std::uint64_t> previous_turrets_;
    std::pmr::vector<std::uint64_t> changed_turrets_;
    std::pmr::vector<double> production_elapsed_;
    std::pmr::vector<std::uint32_t> stored_quantities_;
    ResourceTotals delivered_totals_{};
    std::pmr::vector<Vector3d> deposit_positions_;
    std::pmr::vector<BuildingDock> docks_;
    EnumArray<std::pmr::vector<EntityId>, Team, ResourceType> consumers_;
    TeamArray<std::pmr::vector<TradeSource>> matched_producers_;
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
