#include "ioj/sim/collision/collision_system.h"

#include <ioj/diagnostics.h>
#include <ioj/frame_array.h>
#include <ioj/frame_memory_resource.h>
#include <ioj/rotator_math.h>
#include <ioj/sim/capital_ships/sim.h>
#include <ioj/sim/collision/collision_grid_entities.h>
#include <ioj/sim/entities/entity_lookup_tables.h>
#include <ioj/sim/entities/entity_tables.h>
#include <ioj/sim/fighters/sim.h>
#include <ioj/sim/infrastructure/entities.h>
#include <ioj/sim/levels/level_read_access.h>
#include <ioj/sim/player/sim.h>
#include <ioj/sim/profiling.h>
#include <ioj/sim/repair_craft/sim.h>
#include <ioj/sim/spinners/sim.h>
#include <ioj/sim/turrets/sim.h>
#include <ioj/soa_permutation.h>

#include <oneapi/tbb/blocked_range.h>
#include <oneapi/tbb/parallel_for.h>

#include <algorithm>
#include <memory_resource>
#include <numeric>
#include <utility>

namespace ioj::sim::collision {
/* **************************************** */
// Construction and setup
/* **************************************** */
void CollisionSystem::initialise(CollisionGridSpec const grid_spec,
                                 collision::EntityAABBs const& bounds) {
    uniform_grid_.set_spec(grid_spec);
    entity_aabbs_ = bounds;
}
void CollisionSystem::set_static_collision(WorldAABBs bounds, std::pmr::memory_resource& scratch) {
    uniform_grid_.set_static_aabbs(std::move(bounds), scratch);
}

/* **************************************** */
// Spatial-index lifecycle
/* **************************************** */
void CollisionSystem::refresh_spatial_index(LevelReadAccess const& level) {
    SANDBOX_PROFILE_PHASE("CollisionSystem::refresh_spatial_index");
    auto const& tables{level.entity_tables()};
    CollisionGridEntities entities{tables.health, tables.locations, tables.orientations};
    entities.ids[EntityType::CapitalShip] = level.capitals().get_entities().entity_ids();
    entities.ids[EntityType::Turret] = level.turrets().get_entities().entity_ids();
    entities.ids[EntityType::Fighter] = level.fighters().entities().entity_ids();
    entities.ids[EntityType::RepairCraft] = level.repair_craft().get_entities().entity_ids();
    entities.ids[EntityType::TubeSpinner] = level.spinners().get_entities().entity_ids();
    for (auto const type : entity_type_infrastructure_values) {
        entities.ids[type] = level.infrastructure().ids(type);
    }
    entities.power_nodes = level.infrastructure().rows(EntityType::PowerNode);
    entities.resource_buildings = level.infrastructure().rows(EntityType::ResourceBuilding);
    if (auto const* player{level.player()}) {
        entities.ids[EntityType::PlayerShip] = {&player->unique_entity_id, 1};
    }
    uniform_grid_.rebuild_entity_grid(entity_aabbs_, entities);
}

/* **************************************** */
// Overlap detection
/* **************************************** */
void CollisionSystem::detect_overlaps(EntityLookupTables const& lookups,
                                      std::span<EntityId const> const overlap_candidates,
                                      EntityEntityOverlaps& entity_overlaps,
                                      EntityStaticOverlaps& static_overlaps,
                                      FrameMemoryResource* const scratch_resource) {
    SANDBOX_PROFILE_PHASE("CollisionSystem::detect_overlaps");

    if (overlap_candidates.empty()) {
        entity_overlaps.reset();
        static_overlaps.reset();
        return;
    }

    assert(std::in_range<std::uint32_t>(overlap_candidates.size()));
    auto const candidate_count{static_cast<std::uint32_t>(overlap_candidates.size())};
    FrameArray<WorldAABB> bounds{scratch_resource};
    bounds.set_num(candidate_count);

    FrameArray<std::uint32_t> order{scratch_resource};
    FrameArray<EntityInstanceHandle> handles{scratch_resource};
    order.set_num(candidate_count);
    handles.set_num(candidate_count);
    auto const runs{lookups.lookup_handles(overlap_candidates, order, handles)};
    auto const built{uniform_grid_.entity_world_bounds()};
    auto const built_ids{built.entity_ids()};
    auto const min_points{built.view_min_points().resolve()};
    auto const max_points{built.view_max_points().resolve()};

    // Compact the sorted candidate order in place, keeping one row per live collision bound.
    std::uint32_t valid_count{};
    EntityId previous_id{};
    for (std::uint32_t run{}; run < runs.num; ++run) {
        // Bind the row mapping once for each populated entity-type run.
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-loop-view-accessor-call"
#endif
        auto const rows{uniform_grid_.entity_row_to_aabb_row(runs.types[run])};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
        auto const end{runs.end(run)};
        for (auto index{runs.offsets[run]}; index < end; ++index) {
            auto const candidate{order[index]};
            auto const id{overlap_candidates[candidate]};
            if (id == previous_id) {
                continue;
            }
            previous_id = id;
            auto const handle{handles[candidate]};
            if (!handle.is_valid() || handle.index() >= rows.size()) {
                continue;
            }
            auto const row{rows[handle.index()]};
            if (row == invalid_entity_aabb_row || built_ids[row] != id) {
                continue;
            }
            order[valid_count] = candidate;
            bounds[valid_count] = {min_points[row], max_points[row]};
            ++valid_count;
        }
    }

    // Count first so each candidate can write into a disjoint output span without allocating.
    FrameArray<CollisionUniformGrid::OverlapCounts> counts{scratch_resource};
    FrameArray<CollisionUniformGrid::OverlapCounts> offsets{scratch_resource};
    counts.set_num(valid_count);
    offsets.set_num(valid_count);
    constexpr std::uint32_t grain_size{64};
    auto const range{oneapi::tbb::blocked_range<std::uint32_t>{0, valid_count, grain_size}};
    {
        SANDBOX_PROFILE_SCOPE("overlap_count");
        oneapi::tbb::parallel_for(range, [&](auto const& chunk) {
            SANDBOX_PROFILE_SCOPE("overlap_count_chunk");
            auto const end{chunk.end()};
            for (auto index{chunk.begin()}; index < end; ++index) {
                auto const id{overlap_candidates[order[index]]};
                counts[index] = uniform_grid_.count_overlaps(bounds[index], id);
            }
        });
    }

    {
        SANDBOX_PROFILE_SCOPE("overlap_output_setup");
        std::uint64_t entity_total{};
        std::uint64_t static_total{};
        for (std::uint32_t index{}; index < valid_count; ++index) {
            offsets[index] = {static_cast<OverlapEntryCount>(entity_total),
                              static_cast<OverlapEntryCount>(static_total)};
            entity_total += counts[index].entities;
            static_total += counts[index].static_geometry;
            if (entity_total > EntityEntityOverlaps::max_capacity ||
                static_total > EntityStaticOverlaps::max_capacity ||
                !std::in_range<std::int32_t>(std::max(entity_total, static_total))) {
                fatal_error("Collision-grid overlap count exceeds output capacity");
            }
        }
        entity_overlaps.set_num(static_cast<OverlapEntryCount>(entity_total));
        static_overlaps.set_num(static_cast<OverlapEntryCount>(static_total));
    }

    auto const entity_output{entity_overlaps.view()};
    auto const static_output{static_overlaps.view()};
    auto const first_entity_output{entity_output.first_entities()};
    auto const second_entity_output{entity_output.second_entities()};
    auto const static_entity_output{static_output.entities()};
    auto const static_index_output{static_output.static_geometry_indices()};
    {
        SANDBOX_PROFILE_SCOPE("overlap_fill");
        oneapi::tbb::parallel_for(range, [&](auto const& chunk) {
            SANDBOX_PROFILE_SCOPE("overlap_fill_chunk");
            auto const end{chunk.end()};
            for (auto index{chunk.begin()}; index < end; ++index) {
                auto const count{counts[index]};
                if (count.entities == 0 && count.static_geometry == 0) {
                    continue;
                }
                auto const id{overlap_candidates[order[index]]};
                auto const offset{offsets[index]};
                auto const first_entities{
                    first_entity_output.subspan(offset.entities, count.entities)};
                auto const second_entities{
                    second_entity_output.subspan(offset.entities, count.entities)};
                auto const static_entities{
                    static_entity_output.subspan(offset.static_geometry, count.static_geometry)};
                auto const static_indices{
                    static_index_output.subspan(offset.static_geometry, count.static_geometry)};

                uniform_grid_.write_overlaps(bounds[index], id, first_entities, static_indices);
                for (OverlapEntryCount pair{}; pair < count.entities; ++pair) {
                    auto const other{first_entities[pair]};
                    first_entities[pair] = std::min(id, other);
                    second_entities[pair] = std::max(id, other);
                }
                std::ranges::fill(static_entities, id);
            }
        });
    }

    finalize_overlaps(entity_overlaps, static_overlaps, scratch_resource);
}
void CollisionSystem::finalize_overlaps(EntityEntityOverlaps& entity_overlaps,
                                        EntityStaticOverlaps& static_overlaps,
                                        FrameMemoryResource* const scratch_resource) {
    SANDBOX_PROFILE_SCOPE("CollisionSystem::finalize_overlaps");
    auto const entity_overlap_count{entity_overlaps.num()};
    auto const static_overlap_count{static_overlaps.num()};
    auto const sort_index_count{std::max(entity_overlap_count, static_overlap_count)};
    FrameArray<std::int32_t> sort_indices{scratch_resource};
    sort_indices.reserve(sort_index_count);

    auto const entity_columns{entity_overlaps.view()};
    auto const static_columns{static_overlaps.view()};
    auto const first_entities{entity_columns.first_entities()};
    auto const second_entities{entity_columns.second_entities()};
    auto const static_entities{static_columns.entities()};
    auto const static_indices{static_columns.static_geometry_indices()};

    if (entity_overlap_count > 1) {
        sort_indices.set_num(entity_overlap_count);
        auto const indices{sort_indices.view()};
        std::iota(indices.begin(), indices.end(), 0);
        std::ranges::sort(indices, [&](std::int32_t const lhs, std::int32_t const rhs) {
            auto const lhs_first{first_entities[lhs]};
            auto const rhs_first{first_entities[rhs]};
            return lhs_first < rhs_first ||
                   (lhs_first == rhs_first && second_entities[lhs] < second_entities[rhs]);
        });
        apply_permutation(first_entities, indices);
        apply_permutation(second_entities, indices);

        OverlapEntryCount write_index{1};
        for (OverlapEntryCount read_index{1}; read_index < entity_overlap_count; ++read_index) {
            if (first_entities[read_index] == first_entities[write_index - 1] &&
                second_entities[read_index] == second_entities[write_index - 1]) {
                continue;
            }
            entity_overlaps.copy_element(write_index, entity_columns, read_index);
            ++write_index;
        }
        entity_overlaps.set_num(write_index);
    }

    if (static_overlap_count > 1) {
        sort_indices.set_num(static_overlap_count);
        auto const indices{sort_indices.view()};
        std::iota(indices.begin(), indices.end(), 0);
        std::ranges::sort(indices, [&](std::int32_t const lhs, std::int32_t const rhs) {
            auto const lhs_entity{static_entities[lhs]};
            auto const rhs_entity{static_entities[rhs]};
            return lhs_entity < rhs_entity ||
                   (lhs_entity == rhs_entity && static_indices[lhs] < static_indices[rhs]);
        });
        apply_permutation(static_entities, indices);
        apply_permutation(static_indices, indices);

        OverlapEntryCount write_index{1};
        for (OverlapEntryCount read_index{1}; read_index < static_overlap_count; ++read_index) {
            if (static_entities[read_index] == static_entities[write_index - 1] &&
                static_indices[read_index] == static_indices[write_index - 1]) {
                continue;
            }
            static_overlaps.copy_element(write_index, static_columns, read_index);
            ++write_index;
        }
        static_overlaps.set_num(write_index);
    }
}

/* **************************************** */
// Bounds
/* **************************************** */
auto CollisionSystem::entity_collision_bounds() const -> EntityCellData::CompactConstView {
    return uniform_grid_.entity_world_bounds();
}
auto CollisionSystem::static_collision_bounds() const -> WorldAABBs::CompactConstView {
    return uniform_grid_.static_aabbs().const_view();
}
}
