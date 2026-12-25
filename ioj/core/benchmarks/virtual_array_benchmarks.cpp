#include <ioj/memory/virtual_array.h>
#include <ioj/memory/virtual_region.h>
#include <ioj/require.h>

#include <benchmark/benchmark.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace virtual_array_benchmarks {
struct Component {
    std::array<float, 10> values;
};
static_assert(sizeof(Component) == 40);

auto fields(float& value) -> std::span<float, 1> {
    return std::span<float, 1>{&value, 1};
}
auto fields(Component& component) -> std::span<float, 10> {
    return component.values;
}

template <typename T, typename Container, std::size_t columns>
void populate(std::span<Container, columns> arrays, std::size_t const count) {
    for (std::size_t row{}; row < count; ++row) {
        T value{};
        std::ranges::fill(fields(value), static_cast<float>(row));
        for (auto& array : arrays) {
            array.push_back(value);
        }
    }
}

template <typename T>
void report_throughput(benchmark::State& state,
                       std::size_t const elements,
                       std::size_t const passes = 1) {
    auto const items{state.iterations() * static_cast<std::int64_t>(elements)};
    state.SetItemsProcessed(items);
    state.SetBytesProcessed(items * static_cast<std::int64_t>(sizeof(T) * passes));
}

template <typename T, typename Container, std::size_t columns, bool reserve>
void growth(benchmark::State& state) {
    auto const count{static_cast<std::size_t>(state.range(0))};
    std::size_t capacity{};
    for (auto iteration : state) {
        static_cast<void>(iteration);
        std::array<Container, columns> arrays;
        if constexpr (reserve) {
            for (auto& array : arrays) {
                array.reserve(static_cast<typename Container::size_type>(count));
            }
        }

        populate<T>(std::span{arrays}, count);
        benchmark::DoNotOptimize(arrays.data());
        benchmark::ClobberMemory();
        capacity = arrays.front().capacity();
    }

    state.counters["capacity_per_column"] = static_cast<double>(capacity);
    report_throughput<T>(state, count * columns);
}

enum class Operation { Append, Reserve, Destroy };

template <typename T, typename Container, Operation operation>
void isolated(benchmark::State& state) {
    auto const count{static_cast<std::size_t>(state.range(0))};
    // Amortize timer transitions for small operations, keeping large buffers separate.
    auto const batch_size{std::clamp<std::size_t>((8 * 1024 * 1024) / (count * sizeof(T)), 1, 64)};
    std::vector<Container> batch;
    batch.reserve(batch_size);
    std::size_t capacity{};
    while (state.KeepRunningBatch(static_cast<benchmark::IterationCount>(batch_size))) {
        state.PauseTiming();
        batch.resize(batch_size);
        if constexpr (operation != Operation::Reserve) {
            for (auto& array : batch) {
                array.reserve(static_cast<typename Container::size_type>(count));
                if constexpr (operation == Operation::Destroy) {
                    populate<T>(std::span<Container, 1>{&array, 1}, count);
                }
            }

            if constexpr (operation == Operation::Destroy) {
                capacity = batch.front().capacity();
            }
        }

        benchmark::DoNotOptimize(batch.data());
        benchmark::ClobberMemory();
        state.ResumeTiming();
        if constexpr (operation == Operation::Destroy) {
            batch.clear();
        } else {
            for (auto& array : batch) {
                if constexpr (operation == Operation::Reserve) {
                    array.reserve(static_cast<typename Container::size_type>(count));
                } else {
                    populate<T>(std::span<Container, 1>{&array, 1}, count);
                }
            }

            benchmark::ClobberMemory();
            state.PauseTiming();
            capacity = batch.front().capacity();
            batch.clear();
            state.ResumeTiming();
        }
    }

    state.counters["capacity_per_column"] = static_cast<double>(capacity);
    if constexpr (operation == Operation::Append) {
        report_throughput<T>(state, count);
    }
}

template <typename T, typename Container, bool write>
void sequential(benchmark::State& state) {
    auto const count{static_cast<std::size_t>(state.range(0))};
    Container array;
    array.reserve(static_cast<typename Container::size_type>(count));
    populate<T>(std::span<Container, 1>{&array, 1}, count);
    benchmark::DoNotOptimize(array.data());

    for (auto iteration : state) {
        static_cast<void>(iteration);
        if constexpr (write) {
            for (auto& value : array) {
                for (auto& field : fields(value)) {
                    field += 1.0f;
                }
            }

            benchmark::ClobberMemory();
        } else {
            double sum{};
            for (auto& value : array) {
                for (auto const field : fields(value)) {
                    sum += field;
                }
            }

            benchmark::DoNotOptimize(sum);
        }
    }

    state.counters["capacity_per_column"] = static_cast<double>(array.capacity());
    report_throughput<T>(state, count, write ? 2 : 1);
}

template <typename T, typename Container>
void register_cases(std::string const& name) {
    auto const add =
        [&](char const* scenario, int const columns, std::size_t const count, auto function) {
            ioj::require(std::in_range<typename Container::size_type>(count),
                         "Benchmark count exceeds container size type");

            auto const label{std::string{"virtual_array/"} + scenario + "/" + name +
                             "/columns:" + std::to_string(columns)};
            return benchmark::RegisterBenchmark(label, function)
                ->ArgName("elements")
                ->Arg(static_cast<std::int64_t>(count))
                ->UseRealTime();
        };

    constexpr std::array<std::size_t, 5> counts{1024, 10'000, 100'000, 1'000'000, 10'000'000};
    constexpr auto first_over_page{ioj::memory::os_page_size / sizeof(T) + 1};
    for (auto count{(ioj::memory::os_page_size - 1) / sizeof(T)}; count <= first_over_page;
         ++count) {
        if (std::ranges::find(counts, count) == counts.end()) {
            add("incremental", 1, count, growth<T, Container, 1, false>);
        }
    }

    for (auto const count : counts) {
        add("incremental", 1, count, growth<T, Container, 1, false>);
        add("reserved", 1, count, growth<T, Container, 1, true>);
        add("preallocated_append", 1, count, isolated<T, Container, Operation::Append>);
        add("reserve", 1, count, isolated<T, Container, Operation::Reserve>);
        // Limit untimed population to about 32 MiB per repetition or one large array.
        auto const iterations{std::max<std::size_t>(1, (32 * 1024 * 1024) / (count * sizeof(T)))};
        add("destroy", 1, count, isolated<T, Container, Operation::Destroy>)
            ->Iterations(static_cast<benchmark::IterationCount>(iterations));
        add("read", 1, count, sequential<T, Container, false>);
        add("read_write", 1, count, sequential<T, Container, true>);

        if (count <= 100'000) {
            add("multi_incremental", 6, count, growth<T, Container, 6, false>);
            add("multi_reserved", 6, count, growth<T, Container, 6, true>);
            add("multi_incremental", 32, count, growth<T, Container, 32, false>);
            add("multi_reserved", 32, count, growth<T, Container, 32, true>);
        }
    }
}

auto register_benchmarks() -> bool {
    register_cases<float, ioj::memory::VirtualArray<float>>("VirtualArray/float");
    register_cases<float, std::vector<float>>("vector/float");
    register_cases<Component, ioj::memory::VirtualArray<Component>>("VirtualArray/Component");
    register_cases<Component, std::vector<Component>>("vector/Component");
    return true;
}
auto const benchmarks_registered{register_benchmarks()};
}
