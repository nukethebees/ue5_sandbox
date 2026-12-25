#include "ioj/sim/lasers/sim.h"

#include <ioj/column_math.h>
#include <ioj/parallel_for.h>
#include <ioj/require.h>
#include <ioj/sim/collision/spatial_query_manager.h>
#include <ioj/sim/collision/trace_hits.h>
#include <ioj/sim/damage_queue.h>
#include <ioj/sim/lasers/laser_hit_details.h>
#include <ioj/sim/profiling.h>
#include <ioj/sim/time/phase_checks.h>
#include <ioj/sim/time/sim_clock.h>
#include <ioj/vectors3f.h>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <span>
#include <utility>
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
auto Sim::append_spawn_requests(std::uint32_t const count) -> LaserSpawnRequests::View<false> {
    pending_spawns_.reserve(pending_spawns_.size() + count);
    return pending_spawns_.unchecked_add_uninitialised(count);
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

    auto const requests{std::as_const(pending_spawns_).view()};
    auto const simulation_time{static_cast<float>(inputs.clock.simulation_time())};
    constexpr float fixed_spawn_offset{10.f};
    instances_.reserve(instances_.size() + n_to_add);
    auto const output{instances_.unchecked_add_uninitialised(n_to_add)};
    auto const output_locations{output.locations()};
    auto const output_rotations{output.rotations()};
    auto const output_rotations_xs{output_rotations.xs()};
    auto const output_rotations_ys{output_rotations.ys()};
    auto const output_rotations_zs{output_rotations.zs()};
    auto const output_rotations_ws{output_rotations.ws()};
    auto const output_velocities{output.velocities()};
    auto const output_sources{output.sources()};
    auto const output_damages{output.damages()};
    auto const output_instigator_ids{output.instigator_ids()};
    auto const output_lifetimes_remaining{output.lifetimes_remaining()};
    auto const output_initial_lifetimes{output.initial_lifetimes()};
    auto const output_spawn_times{output.spawn_times()};

    auto const requests_speeds{requests.speeds()};
    auto const requests_max_distances{requests.max_distances()};
    auto const requests_rotations{requests.rotations()};
    auto const requests_rotations_xs{requests_rotations.xs()};
    auto const requests_rotations_ys{requests_rotations.ys()};
    auto const requests_rotations_zs{requests_rotations.zs()};
    auto const requests_rotations_ws{requests_rotations.ws()};
    auto const requests_locations{requests.locations()};
    auto const requests_base_velocities{requests.base_velocities()};
    auto const requests_sources{requests.sources()};
    auto const requests_damages{requests.damages()};
    auto const requests_instigator_ids{requests.instigator_ids()};

    for (std::uint32_t spawn_index{}; spawn_index < n_to_add; ++spawn_index) {
        auto const speed{requests_speeds[spawn_index]};
        auto const lifetime{requests_max_distances[spawn_index] / speed};
        auto const rotation{Quaternion4f{requests_rotations_xs[spawn_index],
                                         requests_rotations_ys[spawn_index],
                                         requests_rotations_zs[spawn_index],
                                         requests_rotations_ws[spawn_index]}};
        auto const direction{rotate_vector(rotation, Vector3f{1.f, 0.f, 0.f})};
        auto const forward_velocity{direction * speed};

        set_vector(output_locations,
                   spawn_index,
                   vector_at(requests_locations, spawn_index) + direction * fixed_spawn_offset);
        output_rotations_xs[spawn_index] = rotation.x();
        output_rotations_ys[spawn_index] = rotation.y();
        output_rotations_zs[spawn_index] = rotation.z();
        output_rotations_ws[spawn_index] = rotation.w();
        set_vector(output_velocities,
                   spawn_index,
                   vector_at(requests_base_velocities, spawn_index) + forward_velocity);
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
    auto const instances{instances_.view()};
    auto const lifetimes{instances.lifetimes_remaining()};

    for (auto& lifetime : lifetimes) {
        lifetime -= dt;
    }

    auto const count{instances.size()};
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

    Vectors3f end_storage{n, 0};
    TraceHits hit_storage{n, 0};
    end_storage.reserve(n);
    hit_storage.reserve(n);
    auto const output_ends{end_storage.unchecked_add_uninitialised(n)};
    auto const trace_results{hit_storage.unchecked_add_uninitialised(n)};
    auto const trace_ends{std::as_const(end_storage).view()};

    auto const instances{std::as_const(instances_).view()};
    auto const locations{instances.locations()};
    auto const velocities{instances.velocities()};
    auto const lifetimes{instances.lifetimes_remaining()};

    parallel_for(n, [=](std::uint32_t const begin, std::uint32_t const end) {
        SANDBOX_PROFILE_SCOPE("trace_job");

        auto const trace_count{end - begin};
        auto const trace_locations{locations.slice(begin, trace_count)};
        auto const trace_velocities{velocities.slice(begin, trace_count)};
        auto const ends{output_ends.slice(begin, trace_count)};
        for (std::uint32_t trace_index{}; trace_index < trace_count; ++trace_index) {
            auto const start{vector_at(trace_locations, trace_index)};
            auto const index{begin + trace_index};
            auto const step{std::min(dt, std::max(0.f, lifetimes[index]))};
            set_vector(ends, trace_index, start + vector_at(trace_velocities, trace_index) * step);
        }

        auto const hits{trace_results.slice(begin, trace_count)};
        inputs.spatial_query_manager.trace_closest_lines(
            &inputs.tables, trace_locations, trace_ends.slice(begin, trace_count), hits);
    });

    auto const hit_entities{trace_results.entities()};
    auto const hit_locations{trace_results.locations()};
    auto const valid_hits{std::ranges::count_if(hit_entities, &EntityId::is_valid)};
    auto const damage{
        inputs.damage_queue.append_uninitialised(static_cast<std::size_t>(valid_hits))};
    auto const recipients{damage.damaged_entities()};
    auto const amounts{damage.damage_amounts()};
    auto const instigators{damage.instigators()};

    auto const hit_count{damage.size()};
    auto& impacts{inputs.impacts};
    require(hit_count <= impacts.max_size() - impacts.size(), "Laser impact storage exhausted");
    impacts.reserve(impacts.size() + hit_count);
    auto const batch{impacts.unchecked_add_uninitialised(hit_count)};
    auto const impact_locations{batch.locations()};
    auto const directions{batch.emission_directions()};
    auto const impact_sources{batch.sources()};

    inputs.pending_removals.reserve(inputs.pending_removals.size() + hit_count);
    auto const damages{instances.damages()};
    auto const instigator_ids{instances.instigator_ids()};
    auto const sources{instances.sources()};

    auto const writable{instances_.view()};
    auto const remaining{writable.lifetimes_remaining()};
    auto const output_locations{writable.locations()};

    constexpr float safe_normal_tolerance{1.e-8f};
    std::uint32_t output{};
    for (std::uint32_t laser_index{}; laser_index < n; ++laser_index) {
        auto const element{static_cast<std::size_t>(laser_index)};
        if (!hit_entities[element].is_valid()) {
            set_vector(output_locations, laser_index, vector_at(trace_ends, laser_index));
            continue;
        }

        remaining[element] = 0.f;
        recipients[output] = hit_entities[element];
        amounts[output] = damages[element];
        instigators[output] = instigator_ids[element];

        auto const velocity{vector_at(velocities, laser_index)};
        auto const length_squared{size_squared(velocity)};
        auto const emission_direction{length_squared < safe_normal_tolerance
                                          ? Vector3f{0.f, 0.f, -1.f}
                                          : velocity * (-1.f / std::sqrt(length_squared))};
        set_vector(impact_locations, output, vector_at(hit_locations, laser_index));
        set_vector(directions, output, emission_direction);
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
