#include <sandbox/simulation_benchmark/benchmark_runner.hpp>

#include <ioj/expected.h>
#include <ioj/format_writer.h>
#include <ioj/levels/authoring/definition_reader.h>
#include <ioj/levels/authoring/level_parser.h>
#include <ioj/memory/bump_resource.h>
#include <ioj/s7/sources.h>
#include <ioj/sim/levels/level_sim.h>
#include <ioj/sim/levels/level_simulation_builder.h>
#include <ioj/sim/levels/level_state.h>
#include <ioj/sim/levels/run_end_reason.h>
#include <ioj/sim/profiling.h>
#include <ioj/sim/time/sim_clock.h>

#include <sbx/memory_resource.h>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <format>
#include <iterator>
#include <limits>
#include <memory_resource>
#include <optional>
#include <print>
#include <thread>
#include <utility>
#include <vector>

namespace ioj::simulation_benchmark {
namespace {
struct FrameMemorySummary {
    void record_tick(sim::LevelSim const& simulation) {
        std::size_t claimed_bytes{};
        std::size_t payload_bytes{};
        auto const& memory{simulation.memory_manager()};
        for (auto const& stats :
             std::array{memory.tick_memory().stats(), memory.phase_memory().stats()}) {
            claimed_bytes += stats.last_frame_claimed_bytes;
            payload_bytes += stats.last_frame_payload_bytes;
            total_padding_bytes += stats.last_frame_padding_bytes;
            total_root_claims += stats.last_frame_root_claim_count;
        }
        // Sum the two pool peaks; they need not occur at the same instant within a tick.
        peak_claimed_bytes = std::max(peak_claimed_bytes, claimed_bytes);
        peak_payload_bytes = std::max(peak_payload_bytes, payload_bytes);
        peak_fighters = std::max(peak_fighters, simulation.fighters().num_instances());
    }

    std::size_t peak_claimed_bytes{};
    std::size_t peak_payload_bytes{};
    std::uint64_t total_padding_bytes{};
    std::uint64_t total_root_claims{};
    std::uint32_t peak_fighters{};
};

struct TickTimingSummary {
    double median_microseconds{};
    double p95_microseconds{};
    double p99_microseconds{};
};

auto summarize_tick_timings(std::pmr::vector<double> timings) -> TickTimingSummary {
    if (timings.empty()) {
        return {};
    }

    std::ranges::sort(timings);
    auto const count{timings.size()};
    auto const median{count % 2 == 0 ? (timings[count / 2 - 1] + timings[count / 2]) / 2.0
                                     : timings[count / 2]};
    auto const nearest_rank = [&timings, count](double const quantile) {
        auto const rank{static_cast<std::size_t>(std::ceil(quantile * static_cast<double>(count)))};
        return timings[std::clamp(rank, std::size_t{1}, count) - 1];
    };
    return {.median_microseconds = median,
            .p95_microseconds = nearest_rank(0.95),
            .p99_microseconds = nearest_rank(0.99)};
}

auto read_error(levels::authoring::LevelDefinitionReadResult const& result) -> std::string {
    return levels::format_diagnostics(result.error());
}

} // namespace

auto calculate_tick_count(double const seconds, Frequency const tick_rate_hz)
    -> std::expected<sim::SimTick, std::string> {
    using Result = std::expected<sim::SimTick, std::string>;

    if (!std::isfinite(seconds) || seconds <= 0.0) {
        return ioj::err<Result>("seconds must be positive and finite");
    }

    auto const ticks{std::ceil(seconds * tick_rate_hz.hz())};
    auto const maximum{static_cast<double>(std::numeric_limits<sim::SimTick::value_type>::max())};
    if (!std::isfinite(ticks) || ticks >= maximum) {
        return ioj::err<Result>("seconds produces a tick count that is too large");
    }

    return ioj::ok<Result>(
        sim::duration_to_tick_period(tick_rate_hz, Duration::make(seconds)).get());
}

auto compile_workload(levels::LevelDefinition const& definition,
                      BenchmarkOptions const& options,
                      std::pmr::memory_resource& memory) -> sim::LevelSimulationBuildResult {
    if (options.fighter_stress_cap && *options.fighter_stress_cap <= 0) {
        return std::unexpected{
            sim::LevelSimulationBuildErrors{"fighter stress cap must be positive"}};
    }
    auto settings{definition.settings()};
    if (options.fighter_stress_cap.has_value()) {
        settings.fighters.max_live_auto_spawned_fighters =
            NonNegative<std::int32_t>::make(*options.fighter_stress_cap);
        settings.fighters.laser.damage = 0;
        auto const health{settings::PositiveHealth{
            sim::Health{std::numeric_limits<sim::Health::value_type>::max() / 2}}};
        settings.fighters.health = health;
        settings.capital_ships.max_health = health;
    }

    auto compiled{sim::make_level_simulation_init_data(
        definition,
        sim::LevelSimInitData{memory},
        settings,
        {.time_scale = PositiveFinite<double>{1.}, .duration = {}})};
    if (compiled && options.fighter_stress_cap) {
        auto const count{compiled->participating_team_count};
        if (count == 0 || *options.fighter_stress_cap % count != 0) {
            sim::LevelSimulationBuildErrors errors{};
            errors.emplace_back("fighter stress cap must divide evenly across participating teams");
            return std::unexpected{std::move(errors)};
        }
    }
    return compiled;
}

auto run_benchmark(BenchmarkOptions const& options) -> std::expected<BenchmarkResult, std::string> {
    using Result = std::expected<BenchmarkResult, std::string>;
    s7::S7Sources sources;
    auto level_result{levels::authoring::DefinitionReader::for_level(options.level_path)
                          .read_script_file(sources, options.level_path, "level-definition")
                          .and_then([&](s7::Ast const& ast) {
                              return levels::with_source_path(
                                  levels::authoring::parse_level(ast, ast.root),
                                  options.level_path);
                          })};
    if (!level_result) {
        return ioj::err<Result>(read_error(level_result));
    }

    auto const& level{*level_result};
    auto& upstream{*sbx::memory::mimalloc_resource()};
    auto compiled{compile_workload(level, options, upstream)};
    if (!compiled) {
        std::string output;
        auto write{ioj::FormatWriter{std::back_inserter(output)}};
        for (auto const& error : compiled.error()) {
            write("{}{}", output.empty() ? "" : "\n", error);
        }

        return ioj::err<Result>(std::move(output));
    }

    memory::BumpResource arena{memory::BumpResource::default_capacity_bytes, upstream};
    std::optional<ioj::sim::LevelResult> simulation_tick_zero_result;
    sim::LevelSim simulation{std::move(*compiled), arena, simulation_tick_zero_result};
    if (simulation.state() == sim::LevelState::Stopped) {
        return ioj::err<Result>("level ended before its first benchmark tick");
    }
    simulation.start();
    auto result{measure_workload(options, simulation, upstream)};
    simulation.stop_run(sim::RunEndReason::DurationReached);
    return result;
}

auto measure_workload(BenchmarkOptions const& options,
                      sim::LevelSim& simulation,
                      std::pmr::memory_resource& upstream,
                      FramePresenter presentation) -> std::expected<BenchmarkResult, std::string> {
    using Result = std::expected<BenchmarkResult, std::string>;
    auto const tick_rate_hz{simulation.clock().tick_rate()};
    auto requested_ticks{calculate_tick_count(options.simulated_seconds, tick_rate_hz)};
    if (!requested_ticks) {
        return ioj::err<Result>(std::move(requested_ticks.error()));
    }

    sim::SimTick warmup_ticks{};
    sim::SimTick saturation_timeout_ticks{};
    if (options.fighter_stress_cap.has_value()) {
        if (!std::isfinite(options.warmup_seconds) || options.warmup_seconds < 0.0) {
            return ioj::err<Result>("warm-up seconds must be finite and non-negative");
        }

        if (options.warmup_seconds > 0.0) {
            auto const ticks{calculate_tick_count(options.warmup_seconds, tick_rate_hz)};
            if (!ticks) {
                return ioj::err<Result>(std::format("invalid warm-up duration: {}", ticks.error()));
            }

            warmup_ticks = *ticks;
        }

        auto const timeout_ticks{
            calculate_tick_count(options.saturation_timeout_seconds, tick_rate_hz)};
        if (!timeout_ticks) {
            return ioj::err<Result>(
                std::format("invalid saturation timeout: {}", timeout_ticks.error()));
        }

        saturation_timeout_ticks = *timeout_ticks;
    }

    if (options.profiler_connection_timeout_seconds.has_value()) {
        if (!sim::profiling::available) {
            return ioj::err<Result>("profiler support is not enabled in this benchmark build");
        }

        std::println(stderr, "{}", profiler_ready_message);
        std::fflush(stderr);

        auto const timeout{
            std::chrono::duration<double>{*options.profiler_connection_timeout_seconds}};
        auto const deadline{std::chrono::steady_clock::now() + timeout};
        while (!sim::profiling::is_connected()) {
            if (std::chrono::steady_clock::now() >= deadline) {
                return ioj::err<Result>("timed out waiting for a profiler connection");
            }

            if (presentation.present) {
                if (auto result{presentation.present(presentation.context, 0.0, {})}; !result) {
                    return ioj::err<Result>(std::move(result.error()));
                }
            }
            std::this_thread::sleep_for(std::chrono::milliseconds{10});
        }
    }

#if defined(IOJ_WITH_TRACY)
    ZoneScopedN("Fighter simulation benchmark");
    if (options.fighter_stress_cap.has_value()) {
        ZoneNameF("Fighter simulation benchmark: %d fighters", *options.fighter_stress_cap);
    }
#endif

    auto const initial_capital_ships{simulation.capital_ships().num_instances()};
    auto const initial_turrets{simulation.turrets().num_instances()};

    auto const tick_period{simulation.clock().tick_period()};
    std::uint64_t advance_calls{};
    auto const advance_one_tick = [&]() -> std::expected<void, std::string> {
        SANDBOX_PROFILE_SCOPE("measure_workload::advance_one_tick");
        if (simulation.state() == sim::LevelState::Stopped) {
            return std::unexpected{"level ended before the requested benchmark duration"};
        }
        auto const previous_ticks{simulation.clock().get_completed_ticks()};
        auto const completion{simulation.advance(tick_period)};
        ++advance_calls;
        if (presentation.present) {
            if (auto result{presentation.present(presentation.context, tick_period, completion)};
                !result) {
                return result;
            }
        }
        if (simulation.clock().get_completed_ticks() == previous_ticks) {
            return ioj::err<std::expected<void, std::string>>(
                "simulation advance did not complete a deterministic tick");
        }

        return {};
    };

    auto const total_started_at{std::chrono::steady_clock::now()};
    sim::SimTick saturation_ticks{};
    if (options.fighter_stress_cap.has_value()) {
        auto const cap{static_cast<std::uint32_t>(*options.fighter_stress_cap)};
        while (simulation.fighters().num_instances() < cap &&
               saturation_ticks < saturation_timeout_ticks) {
            auto advanced{advance_one_tick()};
            if (!advanced) {
                return ioj::err<Result>(std::move(advanced.error()));
            }

            saturation_ticks.set_value(saturation_ticks.value() + 1);
        }

        auto const saturated_count{simulation.fighters().num_instances()};
        if (saturated_count != cap) {
            return ioj::err<Result>(
                std::format("fighter population did not reach configured cap {} within {} "
                            "simulated seconds; reached {}",
                            cap,
                            options.saturation_timeout_seconds,
                            saturated_count));
        }

        auto const spawned_at_saturation{
            simulation.entity_ledger().issued_counts()[sim::EntityType::Fighter]};
        for (sim::SimTick tick{}; tick < warmup_ticks; tick.set_value(tick.value() + 1)) {
            auto advanced{advance_one_tick()};
            if (!advanced) {
                return ioj::err<Result>(std::move(advanced.error()));
            }

            if (simulation.fighters().num_instances() != cap) {
                return ioj::err<Result>(
                    "fighter population changed during post-saturation warm-up");
            }
        }

        if (simulation.entity_ledger().issued_counts()[sim::EntityType::Fighter] !=
            spawned_at_saturation) {
            return ioj::err<Result>("replacement fighters spawned during post-saturation warm-up");
        }
    }

    auto const steady_state_fighters{simulation.fighters().num_instances()};
    auto minimum_measured_fighters{steady_state_fighters};
    auto maximum_measured_fighters{steady_state_fighters};
    auto const fighters_spawned_before_measurement{
        simulation.entity_ledger().issued_counts()[sim::EntityType::Fighter]};
    auto const lasers_spawned_before_measurement{simulation.lasers().get_number_spawned()};
    FrameMemorySummary frame_summary;
    std::pmr::vector<double> tick_microseconds{&upstream};
    tick_microseconds.reserve(static_cast<std::size_t>(requested_ticks->value()));

    auto const started_at{std::chrono::steady_clock::now()};
    {
        SANDBOX_PROFILE_SCOPE("Benchmark measured ticks");
        for (sim::SimTick tick{}; tick < *requested_ticks; tick.set_value(tick.value() + 1)) {
            auto const tick_started_at{std::chrono::steady_clock::now()};
            auto advanced{advance_one_tick()};
            if (!advanced) {
                return ioj::err<Result>(std::move(advanced.error()));
            }

            auto const tick_finished_at{std::chrono::steady_clock::now()};
            tick_microseconds.push_back(
                std::chrono::duration<double, std::micro>{tick_finished_at - tick_started_at}
                    .count());
            frame_summary.record_tick(simulation);

            auto const fighter_count{simulation.fighters().num_instances()};
            minimum_measured_fighters = std::min(minimum_measured_fighters, fighter_count);
            maximum_measured_fighters = std::max(maximum_measured_fighters, fighter_count);
            if (options.fighter_stress_cap.has_value() &&
                fighter_count != static_cast<std::uint32_t>(*options.fighter_stress_cap)) {
                return ioj::err<Result>("fighter population changed during measured ticks");
            }
        }
    }

    auto const finished_at{std::chrono::steady_clock::now()};
    auto const fighter_spawns_during_measurement{
        simulation.entity_ledger().issued_counts()[sim::EntityType::Fighter] -
        fighters_spawned_before_measurement};
    if (options.fighter_stress_cap.has_value() && fighter_spawns_during_measurement != 0) {
        return ioj::err<Result>("replacement fighters spawned during measured ticks");
    }

    auto const& memory{simulation.memory_manager()};
    auto const tick_memory{memory.tick_memory().stats()};
    auto const phase_memory{memory.phase_memory().stats()};
    auto const total_simulation_ticks{simulation.clock().get_completed_ticks()};
    auto const elapsed{std::chrono::duration<double>{finished_at - started_at}.count()};
    auto const total_elapsed{std::chrono::duration<double>{finished_at - total_started_at}.count()};
    auto const timing_summary{summarize_tick_timings(std::move(tick_microseconds))};
    return BenchmarkResult{
        .level_path = options.level_path.generic_string(),
        .level_id = simulation.level_metadata().id.value,
        .level_title = simulation.level_metadata().title,
        .requested_seconds = options.simulated_seconds,
        .tick_rate_hz = simulation.clock().tick_rate().hz(),
        .game_speed = options.game_speed,
        .requested_ticks = *requested_ticks,
        .completed_ticks = *requested_ticks,
        .advance_calls = advance_calls,
        .completed_seconds = static_cast<double>(requested_ticks->value()) / tick_rate_hz.hz(),
        .elapsed_seconds = elapsed,
        .total_elapsed_seconds = total_elapsed,
        .saturation_ticks = saturation_ticks,
        .warmup_ticks = warmup_ticks,
        .measured_ticks = *requested_ticks,
        .total_simulation_ticks = total_simulation_ticks,
        .median_tick_microseconds = timing_summary.median_microseconds,
        .p95_tick_microseconds = timing_summary.p95_microseconds,
        .p99_tick_microseconds = timing_summary.p99_microseconds,
        .configured_fighter_cap = options.fighter_stress_cap.value_or(0),
        .steady_state_fighters = steady_state_fighters,
        .minimum_measured_fighters = minimum_measured_fighters,
        .maximum_measured_fighters = maximum_measured_fighters,
        .fighter_spawns_during_measurement = fighter_spawns_during_measurement,
        .lasers_spawned_during_measurement =
            simulation.lasers().get_number_spawned() - lasers_spawned_before_measurement,
        .initial_capital_ships = initial_capital_ships,
        .initial_turrets = initial_turrets,
        .alive_entities = simulation.entity_ledger().count_alive(),
        .capital_ships = simulation.capital_ships().num_instances(),
        .fighters = simulation.fighters().num_instances(),
        .turrets = simulation.turrets().num_instances(),
        .active_lasers = simulation.lasers().num_instances(),
        .lasers_spawned = simulation.lasers().get_number_spawned(),
        .peak_fighters = frame_summary.peak_fighters,
        .frame_memory_capacity_bytes = tick_memory.capacity_bytes + phase_memory.capacity_bytes,
        .frame_memory_peak_claimed_bytes = frame_summary.peak_claimed_bytes,
        .frame_memory_peak_payload_bytes = frame_summary.peak_payload_bytes,
        .frame_memory_total_padding_bytes = frame_summary.total_padding_bytes,
        .frame_memory_total_root_claims = frame_summary.total_root_claims,
        .frame_memory_overflow_count = tick_memory.overflow_count + phase_memory.overflow_count,
        .hardware_threads = std::thread::hardware_concurrency(),
        .compiler = IOJ_BENCHMARK_COMPILER_ID,
        .build_type = IOJ_BENCHMARK_BUILD_TYPE,
    };
}

auto run_count(BenchmarkOptions const& options) -> std::size_t {
    return std::max(std::size_t{1}, options.fighter_stress_caps.size());
}

auto options_for_run(BenchmarkOptions const& options, std::size_t index) -> BenchmarkOptions {
    auto result{options};
    if (!options.fighter_stress_caps.empty()) {
        result.fighter_stress_cap = options.fighter_stress_caps[index];
        result.fighter_stress_caps.clear();
    }
    if (index > 0) {
        result.profiler_connection_timeout_seconds.reset();
    }
    return result;
}

auto run_headless(BenchmarkOptions const& options) -> int {
#if defined(IOJ_WITH_TRACY) && defined(TRACY_MANUAL_LIFETIME)
    struct ProfilerSession {
        ProfilerSession() { tracy::StartupProfiler(); }
        ~ProfilerSession() { tracy::ShutdownProfiler(); }
    };
    ProfilerSession const profiler;
#endif
    auto const count{run_count(options)};
    for (std::size_t i{}; i < count; ++i) {
        auto result{run_benchmark(options_for_run(options, i))};
        if (!result) {
            std::println(stderr, "{}", result.error());
            return 1;
        }
        if (!write_result(options.output, *result)) {
            std::println(stderr, "Could not write benchmark JSON to stdout");
            return 1;
        }
    }
    return 0;
}

auto write_result(std::FILE* output, BenchmarkResult const& result) -> bool {
    auto const json{to_json(result)};
    return std::fwrite(json.data(), 1, json.size(), output) == json.size() &&
           std::fputc('\n', output) != EOF && std::fflush(output) == 0;
}

auto to_json(BenchmarkResult const& result) -> std::string {
    auto const ticks_per_second{result.elapsed_seconds > 0.0
                                    ? static_cast<double>(result.completed_ticks.value()) /
                                          result.elapsed_seconds
                                    : 0.0};
    auto const mean_tick_microseconds{result.completed_ticks.value() > 0
                                          ? result.elapsed_seconds * 1'000'000.0 /
                                                static_cast<double>(result.completed_ticks.value())
                                          : 0.0};
    auto const realtime_factor{result.tick_rate_hz > 0.0 ? ticks_per_second / result.tick_rate_hz
                                                         : 0.0};

    std::string output;
    auto write{ioj::FormatWriter{std::back_inserter(output)}};
    write(R"({{"schema_version":3,"level":{{"path":{},"id":{},"title":{}}})",
          nlohmann::json(result.level_path).dump(),
          nlohmann::json(result.level_id).dump(),
          nlohmann::json(result.level_title).dump());
    write(R"(,"workload":{{"requested_seconds":{:.17g},"tick_rate_hz":{:.17g},"game_speed":{},)"
          R"("requested_ticks":{},"completed_ticks":{},"completed_seconds":{:.17g},)"
          R"("advance_calls":{},"saturation_ticks":{},"warmup_ticks":{},)"
          R"("measured_ticks":{},"total_simulation_ticks":{}}})",
          result.requested_seconds,
          result.tick_rate_hz,
          result.game_speed,
          result.requested_ticks.value(),
          result.completed_ticks.value(),
          result.completed_seconds,
          result.advance_calls,
          result.saturation_ticks.value(),
          result.warmup_ticks.value(),
          result.measured_ticks.value(),
          result.total_simulation_ticks.value());
    write(R"(,"timing":{{"elapsed_seconds":{:.17g},"total_elapsed_seconds":{:.17g},)"
          R"("ticks_per_second":{:.17g},"realtime_factor":{:.17g},)"
          R"("mean_tick_microseconds":{:.17g},"median_tick_microseconds":{:.17g},)"
          R"("p95_tick_microseconds":{:.17g},"p99_tick_microseconds":{:.17g}}})",
          result.elapsed_seconds,
          result.total_elapsed_seconds,
          ticks_per_second,
          realtime_factor,
          mean_tick_microseconds,
          result.median_tick_microseconds,
          result.p95_tick_microseconds,
          result.p99_tick_microseconds);
    write(R"(,"fighter_stress":{{"enabled":{},"configured_cap":{},"steady_state_fighters":{},)"
          R"("minimum_measured_fighters":{},"maximum_measured_fighters":{},)"
          R"("fighter_spawns_during_measurement":{},"lasers_spawned_during_measurement":{}}})",
          result.configured_fighter_cap > 0,
          result.configured_fighter_cap,
          result.steady_state_fighters,
          result.minimum_measured_fighters,
          result.maximum_measured_fighters,
          result.fighter_spawns_during_measurement,
          result.lasers_spawned_during_measurement);
    write(R"(,"final_state":{{"initial_capital_ships":{},"initial_turrets":{},)"
          R"("alive_entities":{},"capital_ships":{},"fighters":{},"turrets":{},)"
          R"("active_lasers":{},"lasers_spawned":{},"peak_fighters":{}}})",
          result.initial_capital_ships,
          result.initial_turrets,
          result.alive_entities,
          result.capital_ships,
          result.fighters,
          result.turrets,
          result.active_lasers,
          result.lasers_spawned,
          result.peak_fighters);
    write(R"(,"memory":{{"frame_capacity_bytes":{},"frame_peak_claimed_bytes":{},)"
          R"("frame_peak_payload_bytes":{},"frame_total_padding_bytes":{},)"
          R"("frame_total_root_claims":{},"frame_overflow_count":{}}})",
          result.frame_memory_capacity_bytes,
          result.frame_memory_peak_claimed_bytes,
          result.frame_memory_peak_payload_bytes,
          result.frame_memory_total_padding_bytes,
          result.frame_memory_total_root_claims,
          result.frame_memory_overflow_count);
    write(
        R"(,"environment":{{"hardware_threads":{},"compiler":{},"build_type":{},"tracy_enabled":{}}}}})",
        result.hardware_threads,
        nlohmann::json(result.compiler).dump(),
        nlohmann::json(result.build_type).dump(),
        sim::profiling::available);
    return output;
}
} // namespace ioj::simulation_benchmark
