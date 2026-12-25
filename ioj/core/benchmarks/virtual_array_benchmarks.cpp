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

enum class BulkOperation {
    Calculated,
    UncheckedCalculated,
    Copy,
    UncheckedCopy,
    RangeCopy,
    Default,
    DefaultAssign,
    UninitialisedAssign,
};

template <typename T>
void assign_rows(std::span<T> values) {
    auto const count{values.size()};
    for (std::size_t row{}; row < count; ++row) {
        std::ranges::fill(fields(values[row]), static_cast<float>(row));
    }
}

template <typename T, typename Container, BulkOperation operation>
void append_rows(Container& array, std::uint32_t const count, std::span<T const> source) {
    using enum BulkOperation;
    if constexpr (operation == Calculated || operation == UncheckedCalculated) {
        for (std::size_t row{}; row < count; ++row) {
            T value{};
            std::ranges::fill(fields(value), static_cast<float>(row));
            if constexpr (operation == Calculated) {
                array.push_back(value);
            } else {
                array.unchecked_push_back(value);
            }
        }
    } else if constexpr (operation == Copy || operation == UncheckedCopy) {
        for (auto const& value : source) {
            if constexpr (operation == Copy) {
                array.push_back(value);
            } else {
                array.unchecked_push_back(value);
            }
        }
    } else if constexpr (operation == RangeCopy) {
        if constexpr (std::is_same_v<Container, std::vector<T>>) {
            array.insert(array.end(), source.begin(), source.end());
        } else {
            array.push_back(source);
        }
    } else if constexpr (operation == UninitialisedAssign) {
        assign_rows(array.add_uninitialised(count));
    } else {
        if constexpr (std::is_same_v<Container, std::vector<T>>) {
            array.resize(count);
        } else {
            array.add_defaulted(count);
        }

        if constexpr (operation == DefaultAssign) {
            benchmark::ClobberMemory();
            assign_rows<T>({array.data(), count});
        }
    }
}

template <typename T, typename Container, BulkOperation operation>
void bulk(benchmark::State& state, bool const resident) {
    using enum BulkOperation;
    auto const count{static_cast<std::uint32_t>(state.range(0))};
    std::vector<T> source;
    if constexpr (operation == Copy || operation == UncheckedCopy || operation == RangeCopy) {
        source.resize(count);
        assign_rows<T>(source);
    }

    auto const bytes{count * sizeof(T)};
    auto const batch_size{std::clamp<std::size_t>((8 * 1024 * 1024) / bytes, 1, 64)};
    std::vector<Container> batch;
    batch.reserve(batch_size);
    std::size_t capacity{};
    while (state.KeepRunningBatch(static_cast<benchmark::IterationCount>(batch_size))) {
        state.PauseTiming();
        batch.resize(batch_size);
        for (auto& array : batch) {
            array.reserve(count);
            if (resident) {
                if constexpr (std::is_same_v<Container, std::vector<T>>) {
                    array.resize(count);
                    benchmark::DoNotOptimize(array.data());
                    benchmark::ClobberMemory();
                    array.clear();
                } else {
                    std::memset(array.data(), 0, bytes);
                }
            }
        }

        benchmark::DoNotOptimize(batch.data());
        benchmark::ClobberMemory();
        state.ResumeTiming();
        for (auto& array : batch) {
            append_rows<T, Container, operation>(array, count, source);
        }
        benchmark::ClobberMemory();
        state.PauseTiming();

        // Check a complete destination once per run, including every Component field.
        if (capacity == 0) {
            auto& result{batch.front()};
            capacity = result.capacity();
            ioj::require(result.size() == count, "Incorrect bulk size");
            for (std::uint32_t row{}; row < count; ++row) {
                auto const expected{operation == Default ? 0.0f : static_cast<float>(row)};
                for (auto const field : fields(result[row])) {
                    ioj::require(field == expected, "Incorrect bulk value");
                }
            }
        }

        batch.clear();
        state.ResumeTiming();
    }

    state.counters["capacity_per_column"] = static_cast<double>(capacity);
    report_throughput<T>(state, count);
}

template <typename T, typename Container>
void register_bulk_cases(std::string const& name) {
    using enum BulkOperation;
    for (auto const resident : {false, true}) {
        auto const add = [&](char const* scenario, auto function) {
            auto const label{std::string{"virtual_array_bulk/"} + scenario + "/" + name +
                             (resident ? "/resident" : "/first_touch")};
            benchmark::RegisterBenchmark(label, function, resident)
                ->ArgName("elements")
                ->Arg(1024)
                ->Arg(100'000)
                ->Arg(1'000'000)
                ->UseRealTime();
        };

        add("calculated", bulk<T, Container, Calculated>);
        add("copy", bulk<T, Container, Copy>);
        add("range_copy", bulk<T, Container, RangeCopy>);
        add("default", bulk<T, Container, Default>);
        add("default_assign", bulk<T, Container, DefaultAssign>);
        if constexpr (std::is_same_v<Container, ioj::memory::VirtualArray<T>>) {
            add("unchecked_calculated", bulk<T, Container, UncheckedCalculated>);
            add("unchecked_copy", bulk<T, Container, UncheckedCopy>);
            add("uninitialised_assign", bulk<T, Container, UninitialisedAssign>);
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
