#include <ioj/sim/fighters/fighter_entity_data.h>
#include <ioj/sim/lasers/laser_hit_details.h>
#include <ioj/sim/lasers/laser_instances.h>
#include <ioj/vector_operations.h>

#include <benchmark/benchmark.h>

#include <algorithm>
#include <cstdint>
#include <utility>

namespace ioj::soa_benchmarks {
inline constexpr std::uint32_t row_count{4096};

namespace {
template <typename Owner>
void bulk_creation(benchmark::State& state) {
    auto const count{static_cast<std::uint32_t>(state.range(0))};
    for (auto iteration : state) {
        Owner owner{count};
        owner.reserve(count);
        owner.unchecked_add_defaulted(count);
        benchmark::DoNotOptimize(owner);
    }
    state.SetItemsProcessed(state.iterations() * count);
}

template <bool Manual>
void laser_hit_accumulation(benchmark::State& state) {
    auto const count{static_cast<std::uint32_t>(state.range(0))};
    auto const batch{static_cast<std::uint32_t>(state.range(1))};
    sim::LaserHitDetails source{batch};
    source.reserve(batch);
    source.unchecked_add_defaulted(batch);
    auto const hits{std::as_const(source).view()};
    auto const locations{hits.locations()};
    auto const directions{hits.emission_directions()};
    auto const sources{hits.sources()};

    sim::LaserHitDetails output{count};
    output.reserve(count);

    for (auto iteration : state) {
        output.reset();
        for (std::uint32_t first{}; first < count; first += batch) {
            if constexpr (Manual) {
                auto const rows{output.unchecked_add_uninitialised(batch)};
                copy_vectors(rows.locations(), locations);
                copy_vectors(rows.emission_directions(), directions);
                std::ranges::copy(sources, rows.sources().begin());
            } else {
                output.unchecked_append(hits);
            }
        }

        benchmark::DoNotOptimize(output);
        benchmark::ClobberMemory();
    }

    state.SetItemsProcessed(state.iterations() * count);
}

__declspec(noinline) void fighter_narrow_kernel(sim::FighterEntityData::View<false> const view) {
    auto const locations{view.target_locations().xs()};
    auto const velocities{view.target_velocities().xs()};
    auto const count{view.size()};
    for (std::uint32_t index{}; index < count; ++index) {
        locations[index] += velocities[index] + 1.f;
    }
}

__declspec(noinline) void laser_narrow_kernel(sim::lasers::LaserInstances::View<false> const view) {
    auto const locations{view.locations().xs()};
    auto const velocities{view.velocities().xs()};
    auto const lifetimes{view.lifetimes_remaining()};
    auto const count{view.size()};
    for (std::uint32_t index{}; index < count; ++index) {
        locations[index] += velocities[index] + 1.f;
        lifetimes[index] -= 0.016f;
    }
}

template <typename View>
__declspec(noinline) void broad_kernel(View const view) {
    auto const& [count, ... columns]{view};
    template for (auto* column : {columns...}) {
        for (std::uint32_t index{}; index < count; ++index) {
            benchmark::DoNotOptimize(column[index]);
        }
    }
}

void fighter_narrow_iteration(benchmark::State& state) {
    auto const count{static_cast<std::uint32_t>(state.range(0))};
    sim::FighterEntityData owner{count};
    owner.reserve(count);
    auto const view{owner.unchecked_add_defaulted(count)};
    for (auto iteration : state) {
        fighter_narrow_kernel(view);
        benchmark::ClobberMemory();
    }
    state.SetItemsProcessed(state.iterations() * count);
}

void laser_narrow_iteration(benchmark::State& state) {
    auto const count{static_cast<std::uint32_t>(state.range(0))};
    sim::lasers::LaserInstances owner{count};
    owner.reserve(count);
    auto const view{owner.unchecked_add_defaulted(count)};
    for (auto iteration : state) {
        laser_narrow_kernel(view);
        benchmark::ClobberMemory();
    }
    state.SetItemsProcessed(state.iterations() * count);
}

template <typename Owner>
void broad_iteration(benchmark::State& state) {
    auto const count{static_cast<std::uint32_t>(state.range(0))};
    Owner owner{count};
    owner.reserve(count);
    auto const view{owner.unchecked_add_defaulted(count)};
    for (auto iteration : state) {
        broad_kernel(view);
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

BENCHMARK(laser_hit_accumulation<false>)
    ->Name("Production/LaserHit/AppendReset")
    ->Apply(laser_hit_batches);
BENCHMARK(laser_hit_accumulation<true>)
    ->Name("Production/LaserHit/ManualAppendReset")
    ->Apply(laser_hit_batches);
} // namespace
} // namespace ioj::soa_benchmarks
