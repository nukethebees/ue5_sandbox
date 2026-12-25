#include <ioj/memory/virtual_array.h>
#include <ioj/memory/virtual_region.h>
#include <ioj/require.h>

#include <benchmark/benchmark.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <string>
#include <type_traits>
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

template <typename T>
auto row_value(std::size_t const row) -> T {
    T value{};
    std::ranges::fill(fields(value), static_cast<float>(row));
    return value;
}

template <typename T, typename Container, std::size_t columns>
void populate(std::span<Container, columns> arrays, std::size_t const count) {
    for (std::size_t row{}; row < count; ++row) {
        auto const value{row_value<T>(row)};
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
    auto const count{static_cast<std::uint32_t>(state.range(0))};
    std::size_t capacity{};
    for (auto iteration : state) {
        static_cast<void>(iteration);
        std::array<Container, columns> arrays;
        if constexpr (reserve) {
            for (auto& array : arrays) {
                array.reserve(count);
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

template <typename T>
auto batch_size(std::size_t const count) -> std::size_t {
    // Amortize timer transitions for small operations, keeping large buffers separate.
    return std::clamp<std::size_t>((8 * 1024 * 1024) / (count * sizeof(T)), 1, 64);
}

template <typename T, typename Container>
void reserve(benchmark::State& state) {
    auto const count{static_cast<std::uint32_t>(state.range(0))};
    auto const size{batch_size<T>(count)};
    std::vector<Container> batch(size);
    std::size_t capacity{};
    while (state.KeepRunningBatch(static_cast<benchmark::IterationCount>(size))) {
        for (auto& array : batch) {
            array.reserve(count);
        }

        benchmark::DoNotOptimize(batch.data());
        state.PauseTiming();
        capacity = batch.front().capacity();
        batch.clear();
        batch.resize(size);
        state.ResumeTiming();
    }

    state.counters["capacity_per_column"] = static_cast<double>(capacity);
}

template <typename T, typename Container>
void destroy(benchmark::State& state) {
    auto const count{static_cast<std::uint32_t>(state.range(0))};
    auto const size{batch_size<T>(count)};
    std::vector<Container> batch;
    std::size_t capacity{};
    while (state.KeepRunningBatch(static_cast<benchmark::IterationCount>(size))) {
        state.PauseTiming();
        batch.resize(size);
        for (auto& array : batch) {
            array.reserve(count);
            populate<T>(std::span<Container, 1>{&array, 1}, count);
        }

        capacity = batch.front().capacity();
        benchmark::DoNotOptimize(batch.data());
        state.ResumeTiming();
        batch.clear();
    }

    state.counters["capacity_per_column"] = static_cast<double>(capacity);
}

template <typename T, typename Container, bool write>
void sequential(benchmark::State& state) {
    auto const count{static_cast<std::uint32_t>(state.range(0))};
    Container array;
    array.reserve(count);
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
        add("reserve", 1, count, reserve<T, Container>);
        // Limit untimed population to about 32 MiB per repetition or one large array.
        auto const iterations{std::max<std::size_t>(1, (32 * 1024 * 1024) / (count * sizeof(T)))};
        add("destroy", 1, count, destroy<T, Container>)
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

template <typename T>
void assign_rows(std::span<T> values) {
    auto const count{values.size()};
    for (std::size_t row{}; row < count; ++row) {
        values[row] = row_value<T>(row);
    }
}

template <typename T, typename Container>
void bulk(benchmark::State& state, bool const pre_touched, auto append) {
    constexpr bool copies{std::is_invocable_v<decltype(append), Container&, std::span<T const>>};
    auto const count{static_cast<std::uint32_t>(state.range(0))};
    std::vector<T> source;
    if constexpr (copies) {
        source.resize(count);
        assign_rows<T>(source);
    }

    auto const size{batch_size<T>(count)};
    std::vector<Container> batch;
    std::size_t capacity{};
    while (state.KeepRunningBatch(static_cast<benchmark::IterationCount>(size))) {
        state.PauseTiming();
        batch.resize(size);
        for (auto& array : batch) {
            array.reserve(count);
            if (pre_touched) {
                if constexpr (std::is_same_v<Container, std::vector<T>>) {
                    array.resize(count);
                    benchmark::DoNotOptimize(array.data());
                    array.clear();
                } else {
                    std::memset(array.data(), 0, count * sizeof(T));
                }
            }
        }

        benchmark::DoNotOptimize(batch.data());
        state.ResumeTiming();
        for (auto& array : batch) {
            if constexpr (copies) {
                append(array, source);
            } else {
                append(array, count);
            }
        }

        benchmark::ClobberMemory();
        state.PauseTiming();
        if (capacity == 0) {
            ioj::require(batch.front().size() == count, "Incorrect bulk size");
            capacity = batch.front().capacity();
        }

        batch.clear();
        state.ResumeTiming();
    }

    state.counters["capacity_per_column"] = static_cast<double>(capacity);
    report_throughput<T>(state, count);
}

template <typename T, typename Container>
void register_bulk_cases(std::string const& name) {
    auto const initialise = [](Container& array, std::uint32_t count) {
        if constexpr (std::is_same_v<Container, std::vector<T>>) {
            array.resize(count);
        } else {
            array.add_defaulted(count);
        }
    };

    for (auto const pre_touched : {false, true}) {
        auto const add = [&](char const* scenario, auto append) {
            auto const label{std::string{"virtual_array_bulk/"} + scenario + "/" + name +
                             (pre_touched ? "/resident" : "/first_touch")};
            benchmark::RegisterBenchmark(
                label,
                [=](benchmark::State& state) { bulk<T, Container>(state, pre_touched, append); })
                ->ArgName("elements")
                ->Arg(1024)
                ->Arg(100'000)
                ->Arg(1'000'000)
                ->UseRealTime();
        };

        add("calculated", [](Container& array, std::uint32_t count) {
            populate<T>(std::span<Container, 1>{&array, 1}, count);
        });
        add("copy", [](Container& array, std::span<T const> source) {
            for (auto const& value : source) {
                array.push_back(value);
            }
        });
        add("range_copy", [](Container& array, std::span<T const> source) {
            if constexpr (std::is_same_v<Container, std::vector<T>>) {
                array.insert(array.end(), source.begin(), source.end());
            } else {
                array.push_back(source);
            }
        });
        add("default", initialise);
        add("default_assign", [initialise](Container& array, std::uint32_t count) {
            initialise(array, count);
            assign_rows<T>({array.data(), count});
        });

        if constexpr (std::is_same_v<Container, ioj::memory::VirtualArray<T>>) {
            add("unchecked_calculated", [](Container& array, std::uint32_t count) {
                for (std::size_t row{}; row < count; ++row) {
                    array.unchecked_push_back(row_value<T>(row));
                }
            });
            add("unchecked_copy", [](Container& array, std::span<T const> source) {
                for (auto const& value : source) {
                    array.unchecked_push_back(value);
                }
            });
            add("uninitialised_assign", [](Container& array, std::uint32_t count) {
                assign_rows(array.add_uninitialised(count));
            });
        }
    }
}

auto register_benchmarks() -> bool {
    register_cases<float, ioj::memory::VirtualArray<float>>("VirtualArray/float");
    register_cases<float, std::vector<float>>("vector/float");
    register_cases<Component, ioj::memory::VirtualArray<Component>>("VirtualArray/Component");
    register_cases<Component, std::vector<Component>>("vector/Component");
    register_bulk_cases<float, ioj::memory::VirtualArray<float>>("VirtualArray/float");
    register_bulk_cases<float, std::vector<float>>("vector/float");
    register_bulk_cases<Component, ioj::memory::VirtualArray<Component>>("VirtualArray/Component");
    register_bulk_cases<Component, std::vector<Component>>("vector/Component");
    return true;
}
auto const benchmarks_registered{register_benchmarks()};
}
