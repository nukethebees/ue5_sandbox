#include <ioj/sim/entities/fixed_orientations_columns.h>
#include <ioj/sim/fighters/fighter_entity_data.h>
#include <ioj/sim/lasers/laser_hit_details.h>

#include <benchmark/benchmark.h>

#include <algorithm>
#include <cstdint>
#include <string>
#include <type_traits>
#include <utility>

namespace ioj::soa_benchmarks::storage {
inline constexpr std::uint32_t row_count{4096};
inline constexpr std::uint32_t growth_count{100'000};

namespace {
template <bool Single>
void initialise_columns(auto const& rows) {
    auto const& [count, ... columns]{rows};
    template for (auto* column : {columns...}) {
        using T = std::remove_pointer_t<decltype(column)>;
        if constexpr (Single) {
            *column = T{};
        } else {
            std::fill_n(column, count, T{});
        }
    }
}

void pre_touch(auto& owner) {
    owner.reserve(row_count);
    owner.unchecked_add_uninitialised(row_count);
    initialise_columns<false>(owner.view());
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
                auto const rows{owner.slice(index, batch)};
                initialise_columns<Single>(rows);
                auto const& [count, start, ... rest]{rows};
                auto* pointer{start};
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
    initialise_columns<false>(source.view());
    auto const& [count, ... sources]{std::as_const(source).view()};

    Owner output{row_count};
    pre_touch(output);

    for (auto iteration : state) {
        output.reset();
        for (std::uint32_t first{}; first < row_count; first += batch) {
            auto const index{output.unchecked_add_uninitialised(batch)};
            auto const& [size, ... destinations]{output.view()};
            (std::copy_n(sources, count, destinations + index), ...);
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
                    initialise_columns<true>(owner.slice(index, 1));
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
