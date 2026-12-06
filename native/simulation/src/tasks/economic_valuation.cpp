#include "economic_valuation.h"

#include <ioj/sim/entities/entity_ledger.h>
#include <ioj/sim/entities/entity_tables.h>
#include <ioj/sim/infrastructure/economy.h>
#include <ioj/sim/infrastructure/entities.h>
#include <ioj/sim/levels/level_read_access.h>
#include <ioj/sim/sim_clock.h>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <span>

namespace ioj::sim::tasks {
namespace economic_valuation_detail {
struct CellShare {
    std::size_t cell;
    float share;
};

struct CellWeights {
    CellWeights(std::size_t count, std::pmr::memory_resource& scratch)
        : weights(count, 0.f, &scratch)
        , touched{&scratch} {}

    auto at(std::size_t cell) -> float& {
        if (weights[cell] == 0.f) {
            touched.push_back(cell);
        }
        return weights[cell];
    }

    void clear() {
        for (auto const cell : touched) {
            weights[cell] = 0.f;
        }
        touched.clear();
    }

    std::pmr::vector<float> weights;
    std::pmr::vector<std::size_t> touched;
};

struct PowerFeeds {
    PowerFeeds(LevelReadAccess level, InfluenceGrid const& grid, std::pmr::memory_resource& scratch)
        : factory_nodes(level.entity_ledger().issued_counts()[EntityType::PointsFactory], &scratch)
        , resource_nodes(level.entity_ledger().issued_counts()[EntityType::ResourceBuilding],
                         &scratch)
        , cells{&scratch} {
        auto const& economy{level.economy()};
        auto const node_count{level.entity_ledger().issued_counts()[EntityType::PowerNode]};
        cells.resize(node_count);
        std::pmr::vector<std::pmr::vector<EntityId>> parents{&scratch};
        parents.resize(node_count);
        for (auto const& link : economy.power_connections()) {
            auto const destination{link.destination};
            switch (destination.entity_type()) {
                case EntityType::PowerNode:
                    if (economy.generator_hops(link.source) < economy.generator_hops(destination)) {
                        parents[destination.index()].push_back(link.source);
                    }
                    break;
                case EntityType::PointsFactory:
                    factory_nodes[destination.index()] = link.source;
                    break;
                case EntityType::ResourceBuilding:
                    resource_nodes[destination.index()] = link.source;
                    break;
                default:
                    break;
            }
        }

        std::pmr::vector<EntityId> nodes{&scratch};
        for (auto const node : level.infrastructure().ids(EntityType::PowerNode)) {
            if (economy.powered(node)) {
                nodes.push_back(node);
            }
        }
        std::ranges::sort(nodes, {}, [&](EntityId node) { return economy.generator_hops(node); });
        auto const positions{level.entity_tables().locations.const_view<EntityType::PowerNode>()};
        CellWeights upstream{grid.cell_count(), scratch};
        for (auto const node : nodes) {
            auto const& feeds{parents[node.index()]};
            for (auto const parent : feeds) {
                for (auto const entry : cells[parent.index()]) {
                    upstream.at(entry.cell) += entry.share;
                }
            }

            // Each shortest feed carries an equal share. Every path crosses the node's own cell.
            auto const paths{static_cast<float>(std::max<std::size_t>(1, feeds.size()))};
            if (auto const cell{grid.cell_index(positions[node])}) {
                upstream.at(*cell) = paths;
            }
            auto& cache{cells[node.index()]};
            cache.reserve(upstream.touched.size());
            for (auto const cell : upstream.touched) {
                auto const share{upstream.weights[cell] / paths};
                if (share > 0.f) {
                    cache.push_back({cell, share});
                }
            }
            upstream.clear();
        }
    }

    std::pmr::vector<EntityId> factory_nodes;
    std::pmr::vector<EntityId> resource_nodes;
    std::pmr::vector<std::pmr::vector<CellShare>> cells;
};
}

auto economic_guard_sites(LevelReadAccess level,
                          InfluenceGrid const& grid,
                          TeamArray<EconomicStats>& stats,
                          std::pmr::memory_resource& scratch)
    -> std::pmr::vector<EconomicGuardSite> {
    using namespace economic_valuation_detail;
    stats.fill({});
    std::pmr::vector<EconomicGuardSite> sites{&scratch};
    auto const& economy{level.economy()};
    auto const factories{level.infrastructure().rows(EntityType::PointsFactory)};
    auto const haulers{level.infrastructure().rows(EntityType::Transport)};
    auto const routes{economy.working_routes()};
    if (factories.empty() && haulers.empty()) {
        return sites;
    }

    auto const& settings{economy.settings()};
    auto const& locations{level.entity_tables().locations};
    PowerFeeds const feeds{level, grid, scratch};
    CellWeights stream{grid.cell_count(), scratch};
    auto const add_share = [&](std::size_t cell, float weight) {
        if (weight > 0.f) {
            auto& current{stream.at(cell)};
            current = std::max(current, weight);
        }
    };
    auto const add_asset = [&](Vector3d position) -> std::size_t {
        if (auto const cell{grid.cell_index(position)}) {
            add_share(*cell, settings.building_guard_force);
            return *cell;
        }
        return std::dynamic_extent;
    };
    auto const add_powered_asset = [&](Vector3d position, EntityId supply_node) {
        add_asset(position);
        assert(supply_node.is_valid());
        for (auto const entry : feeds.cells[supply_node.index()]) {
            add_share(entry.cell, entry.share * settings.supplied_guard_force);
        }
    };
    auto const add_demand = [&](Team team, std::size_t cell, float force, EntityId hauler) {
        auto const existing{std::ranges::find_if(
            sites, [&](auto const& site) { return site.team == team && site.cell == cell; })};
        auto& site{existing == sites.end() ? sites.emplace_back(team, cell, 0.f) : *existing};
        site.demand += force;
        if (force > site.largest_stream ||
            (force == site.largest_stream && hauler.is_valid() && !site.hauler.is_valid())) {
            site.largest_stream = force;
            site.hauler = hauler;
        }
    };
    auto const add_income =
        [&](Team team, float points_per_minute, EntityId hauler, std::size_t hauler_cell) {
            stats[team].points_per_minute += points_per_minute;
            for (auto const cell : stream.touched) {
                auto const force{stream.weights[cell] * (points_per_minute / 60.f)};
                add_demand(team, cell, force, cell == hauler_cell ? hauler : EntityId{});
            }
            stream.clear();
        };

    auto const factory_positions{locations.const_view<EntityType::PointsFactory>()};
    if (settings.production_period > 0.f && settings.factory_points > 0) {
        auto const rate{60.f * static_cast<float>(settings.factory_points) /
                        settings.production_period};
        for (auto const& factory : factories) {
            if (economy.powered(factory.id)) {
                add_powered_asset(factory_positions[factory.id],
                                  feeds.factory_nodes[factory.id.index()]);
                add_income(factory.team, rate, {}, std::dynamic_extent);
            }
        }
    }

    auto const teams{level.entity_ledger().history().teams()};
    auto const hauler_positions{locations.const_view<EntityType::Transport>()};
    auto const dock_positions{locations.const_view<EntityType::ResourceBuilding>()};
    auto const dt{level.clock().tick_period()};
    auto const deposit_count{level.entity_ledger().issued_counts()[EntityType::ResourceDeposit]};
    std::pmr::vector<std::uint32_t> deposit_haulers(deposit_count, 0, &scratch);
    for (auto const& route : routes) {
        if (route.producer.entity_type() == EntityType::ResourceDeposit) {
            ++deposit_haulers[route.producer.index()];
        }
    }

    for (auto const& route : routes) {
        auto const team{teams[level.entity_ledger().history_index(route.hauler)]};
        auto const distance{route.round_trip_distance};
        auto const shared{route.producer.entity_type() == EntityType::ResourceDeposit};
        auto const points{shared ? static_cast<double>(settings.deposit_delivery_points)
                                 : static_cast<double>(settings.pickup_points) +
                                       settings.delivery_points};
        ++stats[team].working_routes;
        if (points == 0. || (settings.transport_speed <= 0.f && distance > 0.f)) {
            continue;
        }

        // Each leg takes whole movement ticks and one separate transfer tick.
        auto const movement_ticks{settings.transport_speed > 0.f
                                      ? std::ceil(distance / (2. * settings.transport_speed * dt))
                                      : 0.};
        auto period{2. * (movement_ticks + 1.) * dt};
        if (shared) {
            // All active haulers at this deposit share the same replenishment stream.
            period = std::max(period,
                              static_cast<double>(settings.deposit_refill_period) *
                                  deposit_haulers[route.producer.index()]);
            add_asset(route.pickup_position);
        } else {
            add_powered_asset(dock_positions[route.producer],
                              feeds.resource_nodes[route.producer.index()]);
        }
        auto const rate{static_cast<float>(60. * points / period)};
        auto const hauler_cell{add_asset(hauler_positions[route.hauler])};
        add_powered_asset(dock_positions[route.consumer],
                          feeds.resource_nodes[route.consumer.index()]);
        add_income(team, rate, route.hauler, hauler_cell);
    }

    // Protect the shipment itself, including when a loaded hauler is awaiting a powered depot.
    // Its delivery value is at risk once and does not increase estimated recurring income.
    for (auto const& ship : haulers) {
        auto const source{economy.cargo_source(ship.id)};
        if (source.is_valid() && source.entity_type() == EntityType::ResourceDeposit) {
            if (auto const cell{grid.cell_index(hauler_positions[ship.id])}) {
                auto const force{settings.building_guard_force *
                                 (static_cast<float>(economy.shipment_value(ship.id)) / 60.f)};
                add_demand(ship.team, *cell, force, ship.id);
            }
        }
    }
    return sites;
}
}
