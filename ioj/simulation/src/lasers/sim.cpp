#include "ioj/sim/lasers/sim.h"

#include <ioj/parallel_for.h>
#include <ioj/require.h>
#include <ioj/sim/collision/spatial_query_manager.h>
#include <ioj/sim/collision/trace_scratch.h>
#include <ioj/sim/damage_queue.h>
#include <ioj/sim/lasers/laser_hit_details.h>
#include <ioj/sim/profiling.h>
#include <ioj/sim/time/phase_checks.h>
#include <ioj/sim/time/sim_clock.h>
#include <ioj/sim/vector_projections.h>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace ioj::sim::lasers {

/* **************************************** */
// Construction and tick phases
/* **************************************** */
// Level initialisation
void Sim::initialise(LaserSimConfig const& new_config) {
    config_ = new_config;

    SANDBOX_PROFILE_SCOPE("lasers::Sim::initialise");
    profiling::plot("Sandbox/LaserCount", 0);

    number_spawned_ = 0;
    preallocate_instances();
}
auto Sim::append_spawn_requests(std::uint32_t const count) -> LaserSpawnBatch {
    pending_spawns_.reserve(pending_spawns_.size() + count);
    auto const first{pending_spawns_.unchecked_add_uninitialised(count)};
    return {pending_spawns_, first};
}

// Preparation
void Sim::commit_spawns(PreparationInputs const inputs) {
    assert(is_preparation_mutation_allowed(inputs.clock));
    SANDBOX_PROFILE_SCOPE("lasers::Sim::commit_spawns");
    process_pending_spawns(inputs);
    clear_spawn_buffers();
}

// Action
void Sim::simulate(ActionInputs const inputs) {
    auto const dt{inputs.dt};

    SANDBOX_PROFILE_SCOPE("lasers::Sim::simulate");

    handle_collisions(inputs);
    expire_instances(dt, inputs.pending_removals);
}

// ResolutionCommit
void Sim::cleanup_instances(ResolutionCommitInputs const inputs) {
    auto& pending_removals{inputs.pending_removals};
    assert(inputs.clock.phase() == SimulationPhase::ResolutionCommit);
    remove_instances(pending_removals);
}
void Sim::finish_action() {
    SANDBOX_PROFILE_SCOPE("lasers::Sim::finish_action");
    profiling::plot("Sandbox/LaserCount", num_instances());
}

auto Sim::num_instances() const noexcept -> std::uint32_t {
    return instances_.size();
}

/* **************************************** */
// Spawning
/* **************************************** */

void Sim::preallocate_instances() {
    instances_.reserve(static_cast<std::uint32_t>(config_.n_preallocated_instances.get()));
}

void Sim::process_pending_spawns(PreparationInputs const inputs) {
    SANDBOX_PROFILE_SCOPE("lasers::Sim::process_pending_spawns");

    auto const n_to_add{pending_spawns_.size()};

    if (n_to_add <= 0) {
        return;
    }

    auto const& requests{pending_spawns_};
    auto const simulation_time{static_cast<float>(inputs.clock.simulation_time())};
    constexpr float fixed_spawn_offset{10.f};
    instances_.reserve(instances_.size() + n_to_add);
    auto const first{instances_.unchecked_add_uninitialised(n_to_add)};
    auto const output_locations{locations(instances_).slice(first, n_to_add)};
    auto const output_rotations{rotations(instances_).slice(first, n_to_add)};
    auto const output_velocities{velocities(instances_).slice(first, n_to_add)};
    auto const output_sources{instances_.sources(first)};
    auto const output_damages{instances_.damages(first)};
    auto const output_instigator_ids{instances_.instigator_ids(first)};
    auto const output_lifetimes_remaining{instances_.lifetimes_remaining(first)};
    auto const output_initial_lifetimes{instances_.initial_lifetimes(first)};
    auto const output_spawn_times{instances_.spawn_times(first)};

    auto const requests_speeds{requests.speeds()};
    auto const requests_max_distances{requests.max_distances()};
    auto const requests_rotations{rotations(requests)};
    auto const requests_locations{locations(requests)};
    auto const requests_base_velocities{base_velocities(requests)};
    auto const requests_sources{requests.sources()};
    auto const requests_damages{requests.damages()};
    auto const requests_instigator_ids{requests.instigator_ids()};

    for (std::uint32_t spawn_index{}; spawn_index < n_to_add; ++spawn_index) {
        auto const speed{requests_speeds[spawn_index]};
        auto const lifetime{requests_max_distances[spawn_index] / speed};
        auto const rotation{requests_rotations[spawn_index]};
        auto const direction{rotate_vector(rotation, Vector3f{1.f, 0.f, 0.f})};
        auto const forward_velocity{direction * speed};

        output_locations.set(spawn_index,
                             requests_locations[spawn_index] + direction * fixed_spawn_offset);
        output_rotations.set(spawn_index, rotation);
        output_velocities.set(spawn_index,
                              requests_base_velocities[spawn_index] + forward_velocity);
        output_sources[spawn_index] = requests_sources[spawn_index];
        output_damages[spawn_index] = requests_damages[spawn_index];
        output_instigator_ids[spawn_index] = requests_instigator_ids[spawn_index];
        output_lifetimes_remaining[spawn_index] = lifetime;
        output_initial_lifetimes[spawn_index] = lifetime;
        output_spawn_times[spawn_index] = simulation_time;
    }

    number_spawned_ += n_to_add;
}

/* **************************************** */
// Movement and collision
/* **************************************** */
void Sim::expire_instances(float const dt, std::pmr::vector<LaserIndex>& pending_removals) {
    SANDBOX_PROFILE_SCOPE("lasers::Sim::expire_instances");
    auto const count{instances_.size()};
    auto const lifetimes{std::span{instances_.lifetimes_remaining(), count}};

    for (auto& lifetime : lifetimes) {
        lifetime -= dt;
    }

    for (auto remaining{count}; remaining > 0; --remaining) {
        auto const index{remaining - 1};
        if (lifetimes[index] <= 0.f) {
            pending_removals.push_back(index);
        }
    }
}
void Sim::handle_collisions(ActionInputs const inputs) {
    auto const dt{inputs.dt};

    SANDBOX_PROFILE_SCOPE("lasers::Sim::handle_collisions");

    auto const n{instances_.size()};
    if (n == 0) {
        return;
    }

    TracePositions end_storage{&inputs.scratch_resource};
    TraceHitScratch hit_storage{&inputs.scratch_resource};
    auto const output_ends{end_storage.prepare(n)};
    auto const hit_locations{hit_storage.prepare(n)};
    auto const hit_entities{hit_storage.entities.view()};
    auto const trace_ends{end_storage.view(n)};

    auto const& instances{instances_};
    auto const locations{sim::locations(instances)};
    auto const velocities{sim::velocities(instances)};
    auto const lifetimes{instances.lifetimes_remaining()};

    parallel_for(n,
                 [dt,
                  locations,
                  velocities,
                  lifetimes,
                  output_ends,
                  trace_ends,
                  hit_locations,
                  hit_entities,
                  &tables = inputs.tables,
                  &spatial_queries = inputs.spatial_query_manager](std::uint32_t const begin,
                                                                   std::uint32_t const end) {
                     SANDBOX_PROFILE_SCOPE("trace_job");

                     auto const trace_count{end - begin};
                     auto const trace_locations{locations.slice(begin, trace_count)};
                     auto const trace_velocities{velocities.slice(begin, trace_count)};
                     auto const ends{output_ends.slice(begin, trace_count)};
                     for (std::uint32_t trace_index{}; trace_index < trace_count; ++trace_index) {
                         auto const start{trace_locations[trace_index]};
                         auto const index{begin + trace_index};
                         auto const step{std::min(dt, std::max(0.f, lifetimes[index]))};
                         ends.set(trace_index, start + trace_velocities[trace_index] * step);
                     }

                     spatial_queries.trace_closest_lines(&tables,
                                                         trace_locations,
                                                         trace_ends.slice(begin, trace_count),
                                                         hit_locations.slice(begin, trace_count),
                                                         hit_entities.subspan(begin, trace_count));
                 });

    auto const hit_count{
        static_cast<std::uint32_t>(std::ranges::count_if(hit_entities, &EntityId::is_valid))};
    auto const [damage, first_damage] = inputs.damage_queue.append_uninitialised(hit_count);
    auto const recipients{damage.damaged_entities(first_damage)};
    auto const amounts{damage.damage_amounts(first_damage)};
    auto const instigators{damage.instigators(first_damage)};

    auto& impacts{inputs.impacts};
    require(hit_count <= impacts.max_size() - impacts.size(), "Laser impact storage exhausted");
    impacts.reserve(impacts.size() + hit_count);
    auto const first{impacts.unchecked_add_uninitialised(hit_count)};
    auto const impact_locations{sim::locations(impacts).slice(first, hit_count)};
    auto const directions{emission_directions(impacts).slice(first, hit_count)};
    auto const impact_sources{impacts.sources(first)};

    inputs.pending_removals.reserve(inputs.pending_removals.size() + hit_count);
    auto const damages{instances.damages()};
    auto const instigator_ids{instances.instigator_ids()};
    auto const sources{instances.sources()};

    auto const remaining{instances_.lifetimes_remaining()};
    auto const output_locations{sim::locations(instances_)};

    constexpr float safe_normal_tolerance{1.e-8f};
    std::uint32_t output{};
    for (std::uint32_t laser_index{}; laser_index < n; ++laser_index) {
        auto const element{static_cast<std::size_t>(laser_index)};
        if (!hit_entities[element].is_valid()) {
            output_locations.set(laser_index, trace_ends[laser_index]);
            continue;
        }

        remaining[element] = 0.f;
        recipients[output] = hit_entities[element];
        amounts[output] = damages[element];
        instigators[output] = instigator_ids[element];

        auto const velocity{velocities[laser_index]};
        auto const length_squared{size_squared(velocity)};
        auto const emission_direction{length_squared < safe_normal_tolerance
                                          ? Vector3f{0.f, 0.f, -1.f}
                                          : velocity * (-1.f / std::sqrt(length_squared))};
        impact_locations.set(output, hit_locations[laser_index]);
        directions.set(output, emission_direction);
        impact_sources[output] = sources[element];
        ++output;
    }
}
void Sim::remove_instances(std::span<LaserIndex const> const indices) {
    SANDBOX_PROFILE_SCOPE("lasers::Sim::remove_instances");
    for (auto const index : indices) {
        instances_.unchecked_remove_at_swap(index);
    }
}

/* **************************************** */
// Buffer cleanup and validation
/* **************************************** */
void Sim::clear_spawn_buffers() {
    pending_spawns_.reset();
}

} // namespace lasers
