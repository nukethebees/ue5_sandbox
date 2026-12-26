#include <ioj/sim/entities/fixed_orientations_columns.h>
#include <ioj/sim/fighters/fighter_entity_data.h>
#include <ioj/sim/lasers/laser_hit_details.h>

#include <benchmark/benchmark.h>

#include <algorithm>
#include <cstdint>
#include <string>
#include <type_traits>

namespace ioj::soa_benchmarks::storage {
inline constexpr std::uint32_t row_count{4096};
inline constexpr std::uint32_t growth_count{100'000};

namespace {
template <bool Single>
auto initialise(std::uint32_t count, auto* start, auto*... rest) {
    template for (auto* column : {start, rest...}) {
        using T = std::remove_pointer_t<decltype(column)>;
        if constexpr (Single) {
            *column = T{};
        } else {
            std::fill_n(column, count, T{});
        }
    }
    return start;
}

template <bool Single>
auto initialise_columns(sim::FighterEntityData& owner, std::uint32_t first, std::uint32_t count) {
    return initialise<Single>(count,
                              owner.entity_ids(first),
                              owner.integral_biases(first),
                              owner.float_biases(first),
                              owner.desired_move_locations_xs(first),
                              owner.desired_move_locations_ys(first),
                              owner.desired_move_locations_zs(first),
                              owner.desired_aiming_directions_xs(first),
                              owner.desired_aiming_directions_ys(first),
                              owner.desired_aiming_directions_zs(first),
                              owner.movement_directions_xs(first),
                              owner.movement_directions_ys(first),
                              owner.movement_directions_zs(first),
                              owner.move_distances(first),
                              owner.navigation_update_countdowns_remaining_ticks(first),
                              owner.navigation_update_countdowns_periods(first),
                              owner.separation_steering_xs(first),
                              owner.separation_steering_ys(first),
                              owner.separation_steering_zs(first),
                              owner.navigation_risk_tiers(first),
                              owner.navigation_lower_risk_scan_counts(first),
                              owner.avoidance_choice_indices(first),
                              owner.avoidance_clear_scan_counts(first),
                              owner.attack_cooldowns(first),
                              owner.target_ids(first),
                              owner.target_locations_xs(first),
                              owner.target_locations_ys(first),
                              owner.target_locations_zs(first),
                              owner.target_velocities_xs(first),
                              owner.target_velocities_ys(first),
                              owner.target_velocities_zs(first),
                              owner.intercept_times(first),
                              owner.target_distance_sq(first),
                              owner.target_radii(first),
                              owner.carrier_launched(first));
}

template <bool Single>
auto initialise_columns(sim::LaserHitDetails& owner, std::uint32_t first, std::uint32_t count) {
    return initialise<Single>(count,
                              owner.locations_xs(first),
                              owner.locations_ys(first),
                              owner.locations_zs(first),
                              owner.emission_directions_xs(first),
                              owner.emission_directions_ys(first),
                              owner.emission_directions_zs(first),
                              owner.sources(first));
}

template <bool Single>
auto initialise_columns(sim::FixedOrientationsColumns& owner,
                        std::uint32_t first,
                        std::uint32_t count) {
    return initialise<Single>(count,
                              owner.orientations_xs(first),
                              owner.orientations_ys(first),
                              owner.orientations_zs(first),
                              owner.orientations_ws(first));
}

auto make_batch_copy(sim::LaserHitDetails const& source) {
    return [count = source.size(),
            locations_xs = source.locations_xs(),
            locations_ys = source.locations_ys(),
            locations_zs = source.locations_zs(),
            emission_directions_xs = source.emission_directions_xs(),
            emission_directions_ys = source.emission_directions_ys(),
            emission_directions_zs = source.emission_directions_zs(),
            sources = source.sources()](sim::LaserHitDetails& output, std::uint32_t index) {
        std::copy_n(locations_xs, count, output.locations_xs(index));
        std::copy_n(locations_ys, count, output.locations_ys(index));
        std::copy_n(locations_zs, count, output.locations_zs(index));
        std::copy_n(emission_directions_xs, count, output.emission_directions_xs(index));
        std::copy_n(emission_directions_ys, count, output.emission_directions_ys(index));
        std::copy_n(emission_directions_zs, count, output.emission_directions_zs(index));
        std::copy_n(sources, count, output.sources(index));
    };
}

auto make_batch_copy(sim::FixedOrientationsColumns const& source) {
    return [count = source.size(),
            orientations_xs = source.orientations_xs(),
            orientations_ys = source.orientations_ys(),
            orientations_zs = source.orientations_zs(),
            orientations_ws = source.orientations_ws()](sim::FixedOrientationsColumns& output,
                                                        std::uint32_t index) {
        std::copy_n(orientations_xs, count, output.orientations_xs(index));
        std::copy_n(orientations_ys, count, output.orientations_ys(index));
        std::copy_n(orientations_zs, count, output.orientations_zs(index));
        std::copy_n(orientations_ws, count, output.orientations_ws(index));
    };
}

void pre_touch(auto& owner) {
    owner.reserve(row_count);
    owner.unchecked_add_uninitialised(row_count);
    initialise_columns<false>(owner, 0, row_count);
    benchmark::DoNotOptimize(owner);
    benchmark::ClobberMemory();
    owner.reset();
}

template <typename Owner>
void pre_touched_reserve(benchmark::State& state) {
    Owner owner{row_count};
    pre_touch(owner);

    for (auto iteration : state) {
        for (std::uint32_t required{1}; required <= row_count; ++required) {
            owner.reserve(required);
            benchmark::ClobberMemory();
        }

        benchmark::DoNotOptimize(owner.capacity());
    }

    state.SetItemsProcessed(state.iterations() * row_count);
}

template <typename Owner, bool Initialise, bool Single>
void pre_touched_insert(benchmark::State& state) {
    auto const batch{Single ? 1u : static_cast<std::uint32_t>(state.range(1))};
    Owner owner{row_count};
    pre_touch(owner);

    for (auto iteration : state) {
        owner.reset();
        for (std::uint32_t first{}; first < row_count; first += batch) {
            auto index{owner.unchecked_add_uninitialised(batch)};
            if constexpr (Initialise) {
                auto* pointer{initialise_columns<Single>(owner, index, batch)};
                benchmark::DoNotOptimize(pointer);
            } else {
                benchmark::DoNotOptimize(index);
            }
        }

        benchmark::DoNotOptimize(owner.size());
        benchmark::ClobberMemory();
    }

    state.SetItemsProcessed(state.iterations() * row_count);
}

template <typename Owner>
void pre_touched_copy(benchmark::State& state) {
    auto const batch{static_cast<std::uint32_t>(state.range(1))};
    Owner source{batch};
    source.reserve(batch);
    source.unchecked_add_uninitialised(batch);
    initialise_columns<false>(source, 0, batch);
    auto const copy_batch{make_batch_copy(source)};

    Owner output{row_count};
    pre_touch(output);

    for (auto iteration : state) {
        output.reset();
        for (std::uint32_t first{}; first < row_count; first += batch) {
            auto const index{output.unchecked_add_uninitialised(batch)};
            copy_batch(output, index);
        }

        benchmark::DoNotOptimize(output.size());
        benchmark::ClobberMemory();
    }

    state.SetItemsProcessed(state.iterations() * row_count);
}

template <typename Owner, bool Write>
void incremental_commitment(benchmark::State& state) {
    for (auto iteration : state) {
        state.PauseTiming();
        {
            Owner owner{growth_count};
            state.ResumeTiming();

            if constexpr (Write) {
                for (std::uint32_t required{1}; required <= growth_count; ++required) {
                    owner.reserve(required);
                    auto const index{owner.unchecked_add_uninitialised(1)};
                    initialise_columns<true>(owner, index, 1);
                }

                benchmark::DoNotOptimize(owner.size());
                benchmark::ClobberMemory();
            } else {
                while (owner.capacity() < growth_count) {
                    owner.reserve(owner.capacity() + 1);
                }

                benchmark::DoNotOptimize(owner.capacity());
            }

            state.PauseTiming();
        }
        state.ResumeTiming();
    }

    state.SetItemsProcessed(state.iterations() * growth_count);
}

void register_batches(std::string const& name, auto function) {
    benchmark::RegisterBenchmark(name, function)
        ->ArgNames({"rows", "batch"})
        ->Args({row_count, 1})
        ->Args({row_count, 16})
        ->Args({row_count, 64})
        ->Args({row_count, 256})
        ->Args({row_count, row_count})
        ->UseRealTime();
}

template <typename Owner>
void register_storage(std::string const& name) {
    auto const prefix{"Storage/" + name + "/"};
    auto const touched{prefix + "PreTouched/"};
    auto const single = [&](char const* operation, auto function) {
        benchmark::RegisterBenchmark(touched + operation, function)
            ->ArgName("rows")
            ->Arg(row_count)
            ->UseRealTime();
    };
    single("Reserve", pre_touched_reserve<Owner>);
    single("SingleInitialised", pre_touched_insert<Owner, true, true>);
    single("SingleMetadata", pre_touched_insert<Owner, false, true>);
    register_batches(touched + "BulkInitialised", pre_touched_insert<Owner, true, false>);
    register_batches(touched + "BulkMetadata", pre_touched_insert<Owner, false, false>);

    benchmark::RegisterBenchmark(prefix + "Commit", incremental_commitment<Owner, false>)
        ->ArgName("rows")
        ->Arg(growth_count)
        ->UseRealTime();
    benchmark::RegisterBenchmark(prefix + "CommitInsertWrite", incremental_commitment<Owner, true>)
        ->ArgName("rows")
        ->Arg(growth_count)
        ->UseRealTime();
}

auto register_benchmarks() -> bool {
    register_storage<sim::FixedOrientationsColumns>("FixedOrientations");
    register_storage<sim::FighterEntityData>("Fighter");
    register_batches("Storage/FixedOrientations/PreTouched/BulkCopy",
                     pre_touched_copy<sim::FixedOrientationsColumns>);
    register_batches("Storage/LaserHit/PreTouched/BulkCopy",
                     pre_touched_copy<sim::LaserHitDetails>);
    return true;
}

auto const benchmarks_registered{register_benchmarks()};
} // namespace
} // namespace ioj::soa_benchmarks::storage
