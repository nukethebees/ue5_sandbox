#include <ioj/sim/fighters/fighter_entity_data.h>
#include <ioj/sim/lasers/laser_hit_details.h>
#include <ioj/sim/lasers/laser_instances.h>

#include <benchmark/benchmark.h>

#include <algorithm>
#include <cstdint>
#include <type_traits>

namespace ioj::soa_benchmarks {
inline constexpr std::uint32_t row_count{4096};

namespace {
void for_each_column(sim::FighterEntityData& owner, auto operation) {
    operation(owner.entity_ids());
    operation(owner.integral_biases());
    operation(owner.float_biases());
    operation(owner.desired_move_locations_xs());
    operation(owner.desired_move_locations_ys());
    operation(owner.desired_move_locations_zs());
    operation(owner.desired_aiming_directions_xs());
    operation(owner.desired_aiming_directions_ys());
    operation(owner.desired_aiming_directions_zs());
    operation(owner.movement_directions_xs());
    operation(owner.movement_directions_ys());
    operation(owner.movement_directions_zs());
    operation(owner.move_distances());
    operation(owner.navigation_update_countdowns_remaining_ticks());
    operation(owner.navigation_update_countdowns_periods());
    operation(owner.separation_steering_xs());
    operation(owner.separation_steering_ys());
    operation(owner.separation_steering_zs());
    operation(owner.navigation_risk_tiers());
    operation(owner.navigation_lower_risk_scan_counts());
    operation(owner.avoidance_choice_indices());
    operation(owner.avoidance_clear_scan_counts());
    operation(owner.attack_cooldowns());
    operation(owner.target_ids());
    operation(owner.target_locations_xs());
    operation(owner.target_locations_ys());
    operation(owner.target_locations_zs());
    operation(owner.target_velocities_xs());
    operation(owner.target_velocities_ys());
    operation(owner.target_velocities_zs());
    operation(owner.intercept_times());
    operation(owner.target_distance_sq());
    operation(owner.target_radii());
    operation(owner.carrier_launched());
}

void for_each_column(sim::lasers::LaserInstances& owner, auto operation) {
    operation(owner.sources());
    operation(owner.locations_xs());
    operation(owner.locations_ys());
    operation(owner.locations_zs());
    operation(owner.rotations_xs());
    operation(owner.rotations_ys());
    operation(owner.rotations_zs());
    operation(owner.rotations_ws());
    operation(owner.velocities_xs());
    operation(owner.velocities_ys());
    operation(owner.velocities_zs());
    operation(owner.damages());
    operation(owner.lifetimes_remaining());
    operation(owner.instigator_ids());
    operation(owner.initial_lifetimes());
    operation(owner.spawn_times());
}

void for_each_column(sim::LaserHitDetails& owner, auto operation) {
    operation(owner.locations_xs());
    operation(owner.locations_ys());
    operation(owner.locations_zs());
    operation(owner.emission_directions_xs());
    operation(owner.emission_directions_ys());
    operation(owner.emission_directions_zs());
    operation(owner.sources());
}

void initialise_columns(auto& owner) {
    auto const count{owner.size()};
    for_each_column(owner, [count](auto* column) {
        using T = std::remove_pointer_t<decltype(column)>;
        std::fill_n(column, count, T{});
    });
}

template <typename Owner>
void bulk_creation(benchmark::State& state) {
    auto const count{static_cast<std::uint32_t>(state.range(0))};
    for (auto iteration : state) {
        Owner owner{count};
        owner.reserve(count);
        owner.unchecked_add_uninitialised(count);
        initialise_columns(owner);
        benchmark::DoNotOptimize(owner);
    }
    state.SetItemsProcessed(state.iterations() * count);
}

void laser_hit_accumulation(benchmark::State& state) {
    auto const count{static_cast<std::uint32_t>(state.range(0))};
    auto const batch{static_cast<std::uint32_t>(state.range(1))};
    sim::LaserHitDetails source{batch};
    source.reserve(batch);
    source.unchecked_add_uninitialised(batch);
    initialise_columns(source);

    sim::LaserHitDetails output{count};
    output.reserve(count);

    for (auto iteration : state) {
        output.reset();
        for (std::uint32_t first{}; first < count; first += batch) {
            auto const index{output.unchecked_add_uninitialised(batch)};
            std::copy_n(source.locations_xs(), batch, output.locations_xs(index));
            std::copy_n(source.locations_ys(), batch, output.locations_ys(index));
            std::copy_n(source.locations_zs(), batch, output.locations_zs(index));
            std::copy_n(
                source.emission_directions_xs(), batch, output.emission_directions_xs(index));
            std::copy_n(
                source.emission_directions_ys(), batch, output.emission_directions_ys(index));
            std::copy_n(
                source.emission_directions_zs(), batch, output.emission_directions_zs(index));
            std::copy_n(source.sources(), batch, output.sources(index));
        }

        benchmark::DoNotOptimize(output);
        benchmark::ClobberMemory();
    }

    state.SetItemsProcessed(state.iterations() * count);
}

__declspec(noinline) void
    fighter_narrow_kernel(float* locations, float const* velocities, std::uint32_t count) {
    for (std::uint32_t index{}; index < count; ++index) {
        locations[index] += velocities[index] + 1.f;
    }
}

__declspec(noinline) void laser_narrow_kernel(float* locations,
                                              float const* velocities,
                                              float* lifetimes,
                                              std::uint32_t count) {
    for (std::uint32_t index{}; index < count; ++index) {
        locations[index] += velocities[index] + 1.f;
        lifetimes[index] -= 0.016f;
    }
}

template <typename Owner>
__declspec(noinline) void broad_kernel(Owner& owner) {
    auto const count{owner.size()};
    for_each_column(owner, [count](auto* column) {
        for (std::uint32_t index{}; index < count; ++index) {
            benchmark::DoNotOptimize(column[index]);
        }
    });
}

void fighter_narrow_iteration(benchmark::State& state) {
    auto const count{static_cast<std::uint32_t>(state.range(0))};
    sim::FighterEntityData owner{count};
    owner.reserve(count);
    owner.unchecked_add_uninitialised(count);
    initialise_columns(owner);
    auto* const locations{owner.target_locations_xs()};
    auto const* const velocities{owner.target_velocities_xs()};
    for (auto iteration : state) {
        fighter_narrow_kernel(locations, velocities, count);
        benchmark::ClobberMemory();
    }
    state.SetItemsProcessed(state.iterations() * count);
}

void laser_narrow_iteration(benchmark::State& state) {
    auto const count{static_cast<std::uint32_t>(state.range(0))};
    sim::lasers::LaserInstances owner{count};
    owner.reserve(count);
    owner.unchecked_add_uninitialised(count);
    initialise_columns(owner);
    auto* const locations{owner.locations_xs()};
    auto const* const velocities{owner.velocities_xs()};
    auto* const lifetimes{owner.lifetimes_remaining()};
    for (auto iteration : state) {
        laser_narrow_kernel(locations, velocities, lifetimes, count);
        benchmark::ClobberMemory();
    }
    state.SetItemsProcessed(state.iterations() * count);
}

template <typename Owner>
void broad_iteration(benchmark::State& state) {
    auto const count{static_cast<std::uint32_t>(state.range(0))};
    Owner owner{count};
    owner.reserve(count);
    owner.unchecked_add_uninitialised(count);
    initialise_columns(owner);
    for (auto iteration : state) {
        broad_kernel(owner);
    }
    state.SetItemsProcessed(state.iterations() * count);
}

BENCHMARK(bulk_creation<sim::FighterEntityData>)
    ->Name("Production/Fighter/BulkCreation")
    ->Arg(row_count);
BENCHMARK(fighter_narrow_iteration)->Name("Production/Fighter/NarrowIteration")->Arg(row_count);
BENCHMARK(broad_iteration<sim::FighterEntityData>)
    ->Name("Production/Fighter/BroadIteration")
    ->Arg(row_count);

BENCHMARK(bulk_creation<sim::lasers::LaserInstances>)
    ->Name("Production/Laser/BulkCreation")
    ->Arg(row_count);
BENCHMARK(laser_narrow_iteration)->Name("Production/Laser/NarrowIteration")->Arg(row_count);
BENCHMARK(broad_iteration<sim::lasers::LaserInstances>)
    ->Name("Production/Laser/BroadIteration")
    ->Arg(row_count);

void laser_hit_batches(benchmark::Benchmark* benchmark) {
    benchmark->ArgsProduct({{row_count}, {1, 16, 64, 256, row_count}});
}

BENCHMARK(laser_hit_accumulation)->Name("Production/LaserHit/CopyReset")->Apply(laser_hit_batches);
} // namespace
} // namespace ioj::soa_benchmarks
