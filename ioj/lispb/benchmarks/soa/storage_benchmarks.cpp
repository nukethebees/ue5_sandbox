#include <ioj/sim/entities/fixed_orientations_columns.h>
#include <ioj/sim/fighters/fighter_entity_data.h>
#include <ioj/sim/lasers/laser_hit_details.h>
#include <ioj/vector_operations.h>

#include <benchmark/benchmark.h>

#include <algorithm>
#include <cstdint>
#include <string>
#include <utility>

namespace ioj::soa_benchmarks::storage {
inline constexpr std::uint32_t row_count{4096};
inline constexpr std::uint32_t growth_count{100'000};

namespace {
void pre_touch(auto& owner) {
    owner.reserve(row_count);
    owner.unchecked_add_defaulted(row_count);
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

template <typename Owner, bool Defaulted, bool Single>
void pre_touched_insert(benchmark::State& state) {
    auto const batch{Single ? 1u : static_cast<std::uint32_t>(state.range(1))};
    Owner owner{row_count};
    pre_touch(owner);

    for (auto iteration : state) {
        owner.reset();
        for (std::uint32_t first{}; first < row_count; first += batch) {
            auto const rows{Defaulted ? owner.unchecked_add_defaulted(batch)
                                      : owner.unchecked_add_uninitialised(batch)};
            // Keep the insertion offset observable without materialising the entire view.
            auto const& [count, start, ... rest]{rows};
            auto* pointer{start};
            benchmark::DoNotOptimize(pointer);
        }

        benchmark::DoNotOptimize(owner.size());
        benchmark::ClobberMemory();
    }

    state.SetItemsProcessed(state.iterations() * row_count);
}

void manual_copy(sim::FixedOrientationsColumns::View<false> destination,
                 sim::FixedOrientationsColumns::View<true> source) {
    auto const from{source.orientations()};
    auto const to{destination.orientations()};
    copy_vectors(to, from);
    std::ranges::copy(from.ws(), to.ws().begin());
}

void manual_copy(sim::LaserHitDetails::View<false> destination,
                 sim::LaserHitDetails::View<true> source) {
    copy_vectors(destination.locations(), source.locations());
    copy_vectors(destination.emission_directions(), source.emission_directions());
    std::ranges::copy(source.sources(), destination.sources().begin());
}

enum class CopyMethod { Manual, Checked, Unchecked };

template <typename Owner, CopyMethod Method>
void pre_touched_copy(benchmark::State& state) {
    auto const batch{static_cast<std::uint32_t>(state.range(1))};
    Owner source{batch};
    source.reserve(batch);
    source.unchecked_add_defaulted(batch);
    auto const rows{std::as_const(source).view()};

    Owner output{row_count};
    pre_touch(output);

    for (auto iteration : state) {
        output.reset();
        for (std::uint32_t first{}; first < row_count; first += batch) {
            if constexpr (Method == CopyMethod::Manual) {
                manual_copy(output.unchecked_add_uninitialised(batch), rows);
            } else if constexpr (Method == CopyMethod::Checked) {
                output.append(rows);
            } else {
                output.unchecked_append(rows);
            }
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
                    auto const& [count, ... columns]{owner.unchecked_add_uninitialised()};
                    template for (auto* column : {columns...}) {
                        *column = {};
                    }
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
    single("SingleDefaulted", pre_touched_insert<Owner, true, true>);
    single("SingleUninitialised", pre_touched_insert<Owner, false, true>);
    register_batches(touched + "BulkDefaulted", pre_touched_insert<Owner, true, false>);
    register_batches(touched + "BulkUninitialised", pre_touched_insert<Owner, false, false>);

    benchmark::RegisterBenchmark(prefix + "Commit", incremental_commitment<Owner, false>)
        ->ArgName("rows")
        ->Arg(growth_count)
        ->UseRealTime();
    benchmark::RegisterBenchmark(prefix + "CommitInsertWrite", incremental_commitment<Owner, true>)
        ->ArgName("rows")
        ->Arg(growth_count)
        ->UseRealTime();
}

template <typename Owner>
void register_copies(std::string const& name) {
    auto const prefix{"Storage/" + name + "/PreTouched/"};
    register_batches(prefix + "ManualCopy", pre_touched_copy<Owner, CopyMethod::Manual>);
    register_batches(prefix + "Append", pre_touched_copy<Owner, CopyMethod::Checked>);
    register_batches(prefix + "UncheckedAppend", pre_touched_copy<Owner, CopyMethod::Unchecked>);
}

auto register_benchmarks() -> bool {
    register_storage<sim::FixedOrientationsColumns>("FixedOrientations");
    register_storage<sim::FighterEntityData>("Fighter");
    register_copies<sim::FixedOrientationsColumns>("FixedOrientations");
    register_copies<sim::LaserHitDetails>("LaserHit");
    return true;
}

auto const benchmarks_registered{register_benchmarks()};
} // namespace
} // namespace ioj::soa_benchmarks::storage
