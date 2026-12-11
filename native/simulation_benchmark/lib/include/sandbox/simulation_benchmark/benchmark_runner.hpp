#pragma once

#include <ioj/enum_array.h>
#include <ioj/frequency.h>
#include <ioj/sim/levels/level_result.h>
#include <ioj/sim/levels/level_simulation_builder.h>
#include <ioj/memory/bump_resource.h>
#include <ioj/memory/statistics.h>
#include <ioj/sim/collision/chunk_directory.h>
#include <ioj/sim/entities/entity_type.h>
#include <ioj/sim/sim_tick.h>

#include <sandbox/simulation_benchmark/command_line.hpp>

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <expected>
#include <memory_resource>
#include <optional>
#include <string>

namespace ioj::sim {
struct LevelSim;
}

namespace ioj::simulation_benchmark {
inline constexpr char profiler_ready_message[]{"ioj benchmark: profiler-ready"};

struct FramePresenter {
    using Result = std::expected<void, std::string>;
    using Completion = std::optional<sim::LevelResult>;

    void* context{};
    Result (*present)(void*, double, Completion const&){};
};

struct WorkloadState {
    EnumArray<std::int32_t, sim::EntityType> entity_counts{};
    std::uint32_t generators{};
    std::uint32_t relays{};
    std::uint32_t producers{};
    std::uint32_t consumers{};
    std::uint32_t powered_consumers{};
    std::uint64_t delivered_resource_units{};
};

struct BenchmarkResult {
    std::string level_path{};
    std::string level_id{};
    std::string level_title{};
    double requested_seconds{};
    double tick_rate_hz{};
    std::uint32_t game_speed{};
    sim::SimTick requested_ticks{};
    sim::SimTick completed_ticks{};
    std::uint64_t advance_calls{};
    double completed_seconds{};
    double elapsed_seconds{};
    double total_elapsed_seconds{};
    sim::SimTick saturation_ticks{};
    sim::SimTick warmup_ticks{};
    sim::SimTick measured_ticks{};
    sim::SimTick total_simulation_ticks{};
    double median_tick_microseconds{};
    double p95_tick_microseconds{};
    double p99_tick_microseconds{};
    std::int32_t configured_fighter_cap{};
    std::uint32_t steady_state_fighters{};
    std::uint32_t minimum_measured_fighters{};
    std::uint32_t maximum_measured_fighters{};
    std::uint32_t fighter_spawns_during_measurement{};
    std::uint32_t lasers_spawned_during_measurement{};
    WorkloadState initial_state{};
    WorkloadState final_state{};
    std::uint32_t initial_capital_ships{};
    std::uint32_t initial_turrets{};
    std::int32_t alive_entities{};
    std::uint32_t capital_ships{};
    std::uint32_t fighters{};
    std::uint32_t turrets{};
    std::uint32_t active_lasers{};
    std::uint32_t lasers_spawned{};
    std::uint32_t peak_fighters{};
    std::uint32_t peak_active_lasers{};
    std::size_t frame_memory_capacity_bytes{};
    std::size_t frame_memory_peak_claimed_bytes{};
    std::size_t frame_memory_peak_payload_bytes{};
    std::uint64_t frame_memory_total_padding_bytes{};
    std::uint64_t frame_memory_total_root_claims{};
    std::uint64_t frame_memory_growth_count{};
    std::size_t tick_retained_bytes{};
    std::size_t phase_retained_bytes{};
    std::size_t arena_used_bytes{};
    std::size_t arena_capacity_bytes{};
    memory::Statistics game_memory{};
    std::size_t level_used_bytes{};
    std::size_t level_capacity_bytes{};
    GridQueryTiming grid_query_timing{};
    sim::collision::CollisionGridStatistics grid{};
    std::uint64_t initial_dynamic_build_nanoseconds{};
    std::uint64_t initial_static_build_nanoseconds{};
    unsigned int hardware_threads{};
    std::string compiler{};
    std::string build_type{};
};

[[nodiscard]] auto calculate_tick_count(double seconds,
                                        Frequency tick_rate_hz = Frequency::make(60.0))
    -> std::expected<sim::SimTick, std::string>;
[[nodiscard]] auto run_benchmark(BenchmarkOptions const& options)
    -> std::expected<BenchmarkResult, std::string>;
[[nodiscard]] auto compile_workload(levels::LevelDefinition const& definition,
                                    BenchmarkOptions const& options,
                                    std::pmr::memory_resource& memory)
    -> sim::LevelSimulationBuildResult;
[[nodiscard]] auto measure_workload(BenchmarkOptions const& options,
                                    levels::LevelDefinition const& level,
                                    sim::LevelSim& simulation,
                                    std::pmr::memory_resource& memory,
                                    memory::BumpResource const& game_arena,
                                    FramePresenter presentation = {})
    -> std::expected<BenchmarkResult, std::string>;
auto run_count(BenchmarkOptions const& options) -> std::size_t;
auto options_for_run(BenchmarkOptions const& options, std::size_t index) -> BenchmarkOptions;
auto run_headless(BenchmarkOptions const& options) -> int;
[[nodiscard]] auto write_result(std::FILE* output, BenchmarkResult const& result) -> bool;
[[nodiscard]] auto to_json(BenchmarkResult const& result) -> std::string;
} // namespace ioj::simulation_benchmark
